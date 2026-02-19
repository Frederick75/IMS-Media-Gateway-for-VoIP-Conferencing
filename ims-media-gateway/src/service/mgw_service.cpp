#include "ims/service/mgw_service.hpp"
#include "ims/common/log.hpp"
#include "ims/common/clock.hpp"
#include "ims/core/srtp_libsrtp2.hpp"

namespace ims::service {

static ims::core::ResourceLimits read_limits(const ims::common::Config& cfg) {
  ims::core::ResourceLimits lim;
  const auto& r = cfg.at("resource");
  lim.max_calls = static_cast<uint32_t>(r.get_i64("max_calls", lim.max_calls));
  lim.max_conferences = static_cast<uint32_t>(r.get_i64("max_conferences", lim.max_conferences));
  lim.max_participants_per_conf = static_cast<uint32_t>(r.get_i64("max_participants_per_conf", lim.max_participants_per_conf));
  lim.rtp_port_range_start = static_cast<uint16_t>(r.get_i64("rtp_port_range_start", lim.rtp_port_range_start));
  lim.rtp_port_range_end = static_cast<uint16_t>(r.get_i64("rtp_port_range_end", lim.rtp_port_range_end));
  return lim;
}

static ims::core::MixerConfig read_mixer_cfg(const ims::common::Config& cfg) {
  ims::core::MixerConfig m;
  const auto& c = cfg.at("media");
  m.frame_ms = static_cast<uint32_t>(c.get_i64("frame_ms", m.frame_ms));
  m.sample_rate_hz = static_cast<uint32_t>(c.get_i64("sample_rate_hz", m.sample_rate_hz));
  m.channels = static_cast<uint32_t>(c.get_i64("channels", m.channels));
    return m;
}

static ims::core::JitterBuffer::Config read_jitter_cfg(const ims::common::Config& cfg) {
  ims::core::JitterBuffer::Config j;
  const auto& c = cfg.at("media");
  j.frame_ms = static_cast<uint16_t>(c.get_i64("frame_ms", j.frame_ms));
  j.playout_delay_ms = static_cast<uint16_t>(c.get_i64("playout_delay_ms", j.playout_delay_ms));
  j.payload_bytes_per_frame = static_cast<uint16_t>(c.get_i64("payload_bytes_per_frame", j.payload_bytes_per_frame));
  j.max_plc_frames = static_cast<uint16_t>(c.get_i64("max_plc_frames", j.max_plc_frames));
  j.plc_attenuation = static_cast<float>(c.get_f64("plc_attenuation", j.plc_attenuation));
  return j;
}

static ims::core::StreamConfig read_stream_cfg(const ims::common::Config& cfg) {
  ims::core::StreamConfig s;
  const auto& c = cfg.at("service");
  s.rtp_listen_ip = c.get_string("rtp_listen_ip", s.rtp_listen_ip);
  s.rtp_listen_port = static_cast<uint16_t>(c.get_i64("rtp_listen_port", s.rtp_listen_port));
  return s;
}

static ims::core::HealthConfig read_health_cfg(const ims::common::Config& cfg) {
  ims::core::HealthConfig h;
  const auto& t = cfg.at("telemetry");
  h.publish_interval_ms = static_cast<uint32_t>(t.get_i64("publish_interval_ms", h.publish_interval_ms));
  return h;
}

MgwService::MgwService(ims::common::Config cfg)
  : cfg_(std::move(cfg)),
    pool_(static_cast<size_t>(cfg_.at("service").get_i64("worker_threads", 4))),
    rm_(read_limits(cfg_)),
    mx_(read_mixer_cfg(cfg_)),
    conf_(rm_, mx_, tel_),
    call_(rm_, tel_),
    stream_(read_stream_cfg(cfg_), tel_),
    router_(tel_),
    health_(read_health_cfg(cfg_), tel_) {}

void MgwService::start() {
  pool_.start();

  const auto mixer_cfg = read_mixer_cfg(cfg_);
  const uint32_t samples_per_frame = static_cast<uint32_t>(mixer_cfg.samples_per_frame());

  router_.set_call_handler([this, samples_per_frame](const ims::core::CallIngressRef& ref, const ims::core::RtpPacket& in){
    // Simple 1:1 bridge. In production you'd do codec negotiation, RTCP, DTMF, silence suppression, etc.
    call_.visit_call(ref.call_id, [&](ims::core::Call& c){
      ims::core::Bearer& dst = ref.from_a ? c.b : c.a;
      ims::core::RtpPacket out{};
      out.hdr.vpxcc = 0x80;
      out.hdr.mpt = static_cast<uint8_t>(dst.payload_type & 0x7F);
      out.hdr.seq = ++dst.tx_seq;
      out.hdr.ts = dst.tx_ts;
      out.hdr.ssrc = dst.ssrc;
      out.payload = in.payload;
      std::vector<uint8_t> wire;
      ims::core::rtp_serialize(out, wire);
      (void)stream_.send_rtp_raw(dst.ep.ip, dst.ep.port, wire.data(), wire.size());
      dst.tx_ts += samples_per_frame;
    });
  });

  // Jitter/plc configuration.
  router_.set_jitter_config(read_jitter_cfg(cfg_));

  // Bind RTP receive path: parse -> router -> jitter -> mixer input
  stream_.set_rx_handler([this](const ims::core::RemoteKey& src, const ims::core::RtpPacket& pkt){
    router_.on_rtp(src, pkt);
  });

  // Optional SRTP (libsrtp2). If IMS_MGW_USE_LIBSRTP2 is OFF at build-time, this is a no-op.
  if (cfg_.at("service").get_bool("srtp_enabled", false)) {
    const std::string key = cfg_.at("service").get_string("srtp_master_key_hex", "");
    if (!key.empty()) {
      stream_.set_srtp(ims::core::make_libsrtp2_context(key));
    }
  }

  stream_.start();
  health_.start();

  mixer_thread_ = std::thread([this]{
    while(!stop_.stop_requested()) {
      mixer_tick();
      ims::common::sleep_for_ms(static_cast<uint32_t>(cfg_.at("media").get_i64("frame_ms", 20)));
    }
  });

  IMS_LOG_INFO("MgwService started");
}

void MgwService::stop() {
  stop_.request_stop();
  if (mixer_thread_.joinable()) mixer_thread_.join();
  health_.stop();
  stream_.stop();
  pool_.stop();
  IMS_LOG_INFO("MgwService stopped");
}

void MgwService::handle_mrfc(const ims::control::MrfcMessage& msg) {
  std::visit([this](auto&& cmd){
    using T = std::decay_t<decltype(cmd)>;
    if constexpr (std::is_same_v<T, ims::control::CreateConference>) {
      conf_.create_conference(cmd.conf_id);
    } else if constexpr (std::is_same_v<T, ims::control::AddParticipant>) {
      ims::core::Endpoint ep{cmd.endpoint_id, cmd.rtp_ip, cmd.rtp_port};
      conf_.add_participant(cmd.conf_id, std::move(ep));
      router_.bind_conference_endpoint({cmd.rtp_ip, cmd.rtp_port}, {cmd.conf_id, cmd.endpoint_id});
    } else if constexpr (std::is_same_v<T, ims::control::RemoveParticipant>) {
      // Unbind by looking up the participant's remote tuple first.
      auto snap = conf_.participants_snapshot(cmd.conf_id);
      auto it = snap.find(cmd.endpoint_id);
      if (it != snap.end()) {
        router_.unbind_conference_endpoint({it->second.ep.ip, it->second.ep.port});
      }
      conf_.remove_participant(cmd.conf_id, cmd.endpoint_id);
    } else if constexpr (std::is_same_v<T, ims::control::TerminateConference>) {
      // Unbind all participants for this conference.
      auto snap = conf_.participants_snapshot(cmd.conf_id);
      for (const auto& [_, b] : snap) router_.unbind_conference_endpoint({b.ep.ip, b.ep.port});
      conf_.terminate_conference(cmd.conf_id);
    } else if constexpr (std::is_same_v<T, ims::control::CreateCall>) {
      ims::core::Endpoint a{"A", cmd.a_ip, cmd.a_port};
      ims::core::Endpoint b{"B", cmd.b_ip, cmd.b_port};
      call_.create_call(cmd.call_id, std::move(a), std::move(b));
      router_.bind_call_endpoint({cmd.a_ip, cmd.a_port}, {cmd.call_id, true});
      router_.bind_call_endpoint({cmd.b_ip, cmd.b_port}, {cmd.call_id, false});
    } else if constexpr (std::is_same_v<T, ims::control::TerminateCall>) {
      // Unbind call endpoints.
      if (auto c = call_.call_snapshot(cmd.call_id)) {
        router_.unbind_call_endpoint({c->a.ep.ip, c->a.ep.port});
        router_.unbind_call_endpoint({c->b.ep.ip, c->b.ep.port});
      }
      call_.terminate_call(cmd.call_id);
    }
  }, msg.cmd);
}

void MgwService::mixer_tick() {
  // Release jittered frames into mixer input queues.
  router_.pump_jitter([this](const std::string& conf_id, const std::string& endpoint_id, ims::media::Bytes frame){
    mx_.push_encoded_frame(conf_id, endpoint_id, std::move(frame));
  });

  const auto mixer_cfg = read_mixer_cfg(cfg_);
  const uint32_t samples_per_frame = static_cast<uint32_t>(mixer_cfg.samples_per_frame());

  // For each conference, produce mixed frames and transmit to participants.
  for (const auto& conf_id : conf_.conference_ids_snapshot()) {
    // Compute per-participant mix-minus outputs once per tick.
    mx_.tick_conference(conf_id);

    conf_.visit_participants(conf_id, [&](const std::string& /*eid*/, ims::core::Bearer& b){
      ims::media::Bytes mixed;
      if (!mx_.pop_mixed_frame(conf_id, b.ep.id, mixed)) return;

      ims::core::RtpPacket out{};
      out.hdr.vpxcc = 0x80;
      out.hdr.mpt = static_cast<uint8_t>(b.payload_type & 0x7F);
      out.hdr.seq = ++b.tx_seq;
      out.hdr.ts = b.tx_ts;
      out.hdr.ssrc = b.ssrc;
      out.payload = std::move(mixed);

      std::vector<uint8_t> wire;
      ims::core::rtp_serialize(out, wire);
      (void)stream_.send_rtp_raw(b.ep.ip, b.ep.port, wire.data(), wire.size());
      b.tx_ts += samples_per_frame;
    });

    // Expose an "active speaker" presence gauge (1 if known else 0).
    tel_.set_gauge("conf_" + conf_id + "_has_active_speaker", mx_.active_speaker(conf_id).empty() ? 0.0 : 1.0);
  }

  tel_.set_gauge("active_conferences", static_cast<double>(conf_.conference_count()));
  tel_.set_gauge("active_calls", static_cast<double>(call_.call_count()));
}

} // namespace ims::service
