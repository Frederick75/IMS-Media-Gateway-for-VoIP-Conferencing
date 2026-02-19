#include "ims/core/media_router.hpp"
#include <functional>
#include <variant>

namespace ims::core {

size_t RemoteKeyHash::operator()(const RemoteKey& k) const noexcept {
  std::hash<std::string> hs;
  std::hash<uint64_t> hi;
  uint64_t v = (static_cast<uint64_t>(k.port) << 32) ^ static_cast<uint64_t>(hs(k.ip));
  return hi(v);
}

size_t StreamKeyHash::operator()(const StreamKey& k) const noexcept {
  RemoteKeyHash rh;
  std::hash<uint64_t> hi;
  const uint64_t v = (static_cast<uint64_t>(k.ssrc) << 32) ^ static_cast<uint64_t>(rh(k.remote));
  return hi(v);
}

MediaRouter::MediaRouter(ims::common::Telemetry& tel) : tel_(tel) {}

void MediaRouter::set_jitter_config(JitterBuffer::Config cfg) {
  std::lock_guard<std::mutex> lk(mu_);
  jb_cfg_ = cfg;
}

void MediaRouter::set_call_handler(std::function<void(const CallIngressRef&, const RtpPacket&)> cb) {
  std::lock_guard<std::mutex> lk(mu_);
  on_call_ = std::move(cb);
}

void MediaRouter::bind_conference_endpoint(RemoteKey rk, ConfIngressRef ref) {
  std::lock_guard<std::mutex> lk(mu_);
  pending_[std::move(rk)] = StreamState{IngressRef{std::move(ref)}, JitterBuffer{jb_cfg_}};
}

void MediaRouter::unbind_conference_endpoint(const RemoteKey& rk) {
  std::lock_guard<std::mutex> lk(mu_);
  pending_.erase(rk);
  // Remove all active bindings for this remote.
  for (auto it = active_.begin(); it != active_.end(); ) {
    if (it->first.remote == rk) it = active_.erase(it);
    else ++it;
  }
}

void MediaRouter::bind_call_endpoint(RemoteKey rk, CallIngressRef ref) {
  std::lock_guard<std::mutex> lk(mu_);
  pending_[std::move(rk)] = StreamState{IngressRef{std::move(ref)}, JitterBuffer{jb_cfg_}};
}

void MediaRouter::unbind_call_endpoint(const RemoteKey& rk) {
  std::lock_guard<std::mutex> lk(mu_);
  pending_.erase(rk);
  for (auto it = active_.begin(); it != active_.end(); ) {
    if (it->first.remote == rk) it = active_.erase(it);
    else ++it;
  }
}

void MediaRouter::on_rtp(const RemoteKey& src, const RtpPacket& pkt) {
  std::lock_guard<std::mutex> lk(mu_);

  // First try SSRC-aware active map.
  StreamKey sk{src, pkt.hdr.ssrc};
  auto ait = active_.find(sk);
  if (ait != active_.end()) {
    std::visit([&](auto&& r){
      using T = std::decay_t<decltype(r)>;
      if constexpr (std::is_same_v<T, ConfIngressRef>) {
        ait->second.jb.push(pkt.hdr.seq, pkt.payload);
      } else if constexpr (std::is_same_v<T, CallIngressRef>) {
        if (on_call_) on_call_(r, pkt);
      }
    }, ait->second.ref);
    tel_.inc_counter("rtp_routed", 1);
    return;
  }

  // Otherwise, see if we have a pending binding for this remote tuple.
  auto pit = pending_.find(src);
  if (pit == pending_.end()) {
    tel_.inc_counter("rtp_unrouted", 1);
    return;
  }

  // Promote pending -> active by binding SSRC on first packet.
  StreamState st = std::move(pit->second);
  pending_.erase(pit);
  st.bound_ssrc = true;
  st.ssrc = pkt.hdr.ssrc;
  active_.emplace(StreamKey{src, pkt.hdr.ssrc}, std::move(st));
  tel_.inc_counter("rtp_bound_ssrc", 1);

  // Re-dispatch now that it is active.
  auto nit = active_.find(StreamKey{src, pkt.hdr.ssrc});
  if (nit != active_.end()) {
    std::visit([&](auto&& r){
      using T = std::decay_t<decltype(r)>;
      if constexpr (std::is_same_v<T, ConfIngressRef>) {
        nit->second.jb.push(pkt.hdr.seq, pkt.payload);
      } else if constexpr (std::is_same_v<T, CallIngressRef>) {
        if (on_call_) on_call_(r, pkt);
      }
    }, nit->second.ref);
    tel_.inc_counter("rtp_routed", 1);
  }
}

} // namespace ims::core
