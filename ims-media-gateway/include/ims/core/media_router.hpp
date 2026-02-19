#pragma once
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include <functional>
#include <variant>
#include <type_traits>

#include "ims/common/telemetry.hpp"
#include "ims/core/jitter_buffer.hpp"
#include "ims/core/rtp.hpp"

namespace ims::core {

struct RemoteKey {
  std::string ip;
  uint16_t port{0};

  bool operator==(const RemoteKey& o) const { return ip==o.ip && port==o.port; }
};

struct RemoteKeyHash {
  size_t operator()(const RemoteKey& k) const noexcept;
};

struct StreamKey {
  RemoteKey remote;
  uint32_t ssrc{0};
  bool operator==(const StreamKey& o) const { return remote==o.remote && ssrc==o.ssrc; }
};

struct StreamKeyHash {
  size_t operator()(const StreamKey& k) const noexcept;
};

struct ConfIngressRef {
  std::string conf_id;
  std::string endpoint_id;
};

struct CallIngressRef {
  std::string call_id;
  bool from_a{true};
};

using IngressRef = std::variant<ConfIngressRef, CallIngressRef>;

// MediaRouter ties RTP ingress to the correct media context:
// - Conferences: RTP -> per-participant jitter -> MixerEngine input queue
// - Calls: RTP -> simple bridge to other endpoint
class MediaRouter {
 public:
  MediaRouter(ims::common::Telemetry& tel);

  // Configure newly created jitter buffers.
  void set_jitter_config(JitterBuffer::Config cfg);

  void set_call_handler(std::function<void(const CallIngressRef&, const RtpPacket&)> cb);

  void bind_conference_endpoint(RemoteKey rk, ConfIngressRef ref);
  void unbind_conference_endpoint(const RemoteKey& rk);

  void bind_call_endpoint(RemoteKey rk, CallIngressRef ref);
  void unbind_call_endpoint(const RemoteKey& rk);

  // Called from StreamingEngine RX loop after RTP parsing
  void on_rtp(const RemoteKey& src, const RtpPacket& pkt);

  // Called periodically (e.g., every mixer tick) to release jittered frames
  template <typename PushFn>
  void pump_jitter(PushFn&& push_frame);

 private:
  struct StreamState {
    IngressRef ref;
    JitterBuffer jb;
    bool bound_ssrc{false};
    uint32_t ssrc{0};
  };

  ims::common::Telemetry& tel_;
  std::mutex mu_;
  // Pending bindings: MRFC tells us remote ip:port but SSRC may be unknown until first packet.
  std::unordered_map<RemoteKey, StreamState, RemoteKeyHash> pending_;
  // Active bindings: SSRC-aware (remote + SSRC).
  std::unordered_map<StreamKey, StreamState, StreamKeyHash> active_;

  JitterBuffer::Config jb_cfg_{};

  std::function<void(const CallIngressRef&, const RtpPacket&)> on_call_;
};

template <typename PushFn>
void MediaRouter::pump_jitter(PushFn&& push_frame) {
  std::lock_guard<std::mutex> lk(mu_);
  for (auto& [sk, st] : active_) {
    (void)sk;
    auto payload = st.jb.pop_tick();
    if (!payload) continue;
    std::visit([&](auto&& r){
      using T = std::decay_t<decltype(r)>;
      if constexpr (std::is_same_v<T, ConfIngressRef>) {
        push_frame(r.conf_id, r.endpoint_id, std::move(*payload));
      }
    }, st.ref);
    tel_.inc_counter("jb_released_frames", 1);
  }
}

} // namespace ims::core
