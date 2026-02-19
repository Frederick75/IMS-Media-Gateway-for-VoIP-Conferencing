#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <functional>
#include <memory>
#include "ims/common/net.hpp"
#include "ims/common/telemetry.hpp"
#include "ims/core/rtp.hpp"
#include "ims/core/media_router.hpp"
#include "ims/core/srtp.hpp"
#include "ims/core/rtp_codec.hpp"

namespace ims::core {

struct StreamConfig {
  std::string rtp_listen_ip{"0.0.0.0"};
  uint16_t rtp_listen_port{40000};
};

class StreamingEngine {
 public:
  StreamingEngine(StreamConfig cfg, ims::common::Telemetry& tel);
  ~StreamingEngine();

  // Called by service to receive parsed RTP packets.
  void set_rx_handler(std::function<void(const RemoteKey&, const RtpPacket&)> cb);

  void set_srtp(std::shared_ptr<ISrtpContext> ctx);

  void start();
  void stop();

  // Inbound media ingress (called by RTP receive loop / demux)
  void ingest_rtp(const std::string& session_key, const RtpPacket& pkt);

  // Outbound egress (service uses this to transmit mixed frames)
  bool send_rtp_raw(const std::string& dst_ip, uint16_t dst_port,
                    const uint8_t* data, size_t len);

 private:
  void rx_loop();

  StreamConfig cfg_;
  ims::common::Telemetry& tel_;
  ims::common::UdpSocket sock_{};
  std::thread rx_;
  std::atomic<bool> running_{false};

  std::function<void(const RemoteKey&, const RtpPacket&)> on_rx_;
  std::shared_ptr<ISrtpContext> srtp_{std::make_shared<NullSrtpContext>()};
};

} // namespace ims::core
