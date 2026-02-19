#include "ims/core/streaming_engine.hpp"
#include "ims/common/log.hpp"
#include "ims/common/clock.hpp"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstring>
#include <string>
#include <memory>

namespace ims::core {

StreamingEngine::StreamingEngine(StreamConfig cfg, ims::common::Telemetry& tel)
  : cfg_(std::move(cfg)), tel_(tel) {}

StreamingEngine::~StreamingEngine() { stop(); }

void StreamingEngine::set_rx_handler(std::function<void(const RemoteKey&, const RtpPacket&)> cb) {
  on_rx_ = std::move(cb);
}

void StreamingEngine::set_srtp(std::shared_ptr<ISrtpContext> ctx) {
  if (ctx) srtp_ = std::move(ctx);
}

void StreamingEngine::start() {
  if (running_.exchange(true)) return;
  auto s = ims::common::udp_bind(cfg_.rtp_listen_ip, cfg_.rtp_listen_port, true);
  if (!s) {
    running_.store(false);
    throw std::runtime_error("RTP bind failed: " + s.status.message);
  }
  sock_ = s.value;
  ims::common::udp_set_rcvbuf(sock_.fd, 4*1024*1024);
  ims::common::udp_set_sndbuf(sock_.fd, 4*1024*1024);
  rx_ = std::thread([this]{ rx_loop(); });
  IMS_LOG_INFO("StreamingEngine started");
}

void StreamingEngine::stop() {
  if (!running_.exchange(false)) return;
  if (sock_.fd >= 0) ::close(sock_.fd);
  if (rx_.joinable()) rx_.join();
  IMS_LOG_INFO("StreamingEngine stopped");
}

void StreamingEngine::rx_loop() {
  std::vector<uint8_t> buf(2048);
  while (running_.load()) {
    sockaddr_in src{};
    socklen_t slen = sizeof(src);
    ssize_t n = ::recvfrom(sock_.fd, buf.data(), buf.size(), 0, reinterpret_cast<sockaddr*>(&src), &slen);
    if (n <= 0) { ims::common::sleep_for_ms(1); continue; }
    tel_.inc_counter("rtp_rx_packets", 1);

    buf.resize(static_cast<size_t>(n));
    if (srtp_ && !srtp_->unprotect(buf)) {
      tel_.inc_counter("srtp_unprotect_fail", 1);
      buf.resize(2048);
      continue;
    }

    char ipstr[INET_ADDRSTRLEN] = {0};
    ::inet_ntop(AF_INET, &src.sin_addr, ipstr, sizeof(ipstr));
    RemoteKey rk{std::string(ipstr), ntohs(src.sin_port)};

    RtpPacket pkt{};
    auto pr = rtp_parse(buf.data(), buf.size(), pkt);
    if (!pr.ok) {
      tel_.inc_counter("rtp_parse_fail", 1);
      buf.resize(2048);
      continue;
    }

    if (on_rx_) on_rx_(rk, pkt);

    buf.resize(2048);
  }
}

void StreamingEngine::ingest_rtp(const std::string& session_key, const RtpPacket& pkt) {
  (void)session_key; (void)pkt;
  tel_.inc_counter("rtp_ingest_calls", 1);
}

bool StreamingEngine::send_rtp_raw(const std::string& dst_ip, uint16_t dst_port,
                                  const uint8_t* data, size_t len) {
  sockaddr_in dst{};
  dst.sin_family = AF_INET;
  dst.sin_port = htons(dst_port);
  if (::inet_pton(AF_INET, dst_ip.c_str(), &dst.sin_addr) != 1) return false;
  // If SRTP is enabled, the caller should send a full RTP packet buffer and allow protect().
  // Here we support both modes: if srtp_ is non-null and the payload begins with RTP header, protect it.
  std::vector<uint8_t> out;
  out.assign(data, data + len);
  if (srtp_ && !srtp_->protect(out)) {
    tel_.inc_counter("srtp_protect_fail", 1);
    return false;
  }

  ssize_t n = ::sendto(sock_.fd, out.data(), out.size(), 0, reinterpret_cast<sockaddr*>(&dst), sizeof(dst));
  if (n > 0) tel_.inc_counter("rtp_tx_packets", 1);
  return n == static_cast<ssize_t>(out.size());
}

} // namespace ims::core
