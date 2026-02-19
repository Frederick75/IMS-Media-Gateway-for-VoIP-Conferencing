#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <queue>
#include <string>
#include <thread>

#include "ims/control/mrfc_protocol.hpp"

namespace ims::control {

struct TcpMrfcConfig {
  std::string listen_ip{"127.0.0.1"};
  uint16_t listen_port{9900};
};

// Lab-grade MRFC protocol binding over TCP.
// Clients send one JSON object per line, e.g.:
// {"cmd":"CreateConference","conf_id":"conf-1"}
// {"cmd":"AddParticipant","conf_id":"conf-1","endpoint_id":"ue-a","rtp_ip":"127.0.0.1","rtp_port":50000}
class TcpMrfcProtocol final : public IMrfcProtocol {
 public:
  explicit TcpMrfcProtocol(TcpMrfcConfig cfg);
  ~TcpMrfcProtocol() override;

  void start();
  void stop();

  bool receive(MrfcMessage& out) override;

 private:
  void accept_loop();
  void client_loop(int cfd);

  static std::optional<MrfcMessage> parse_json_line(const std::string& line, std::string& err);

  TcpMrfcConfig cfg_;
  std::atomic<bool> running_{false};
  int lfd_{-1};
  std::thread th_;

  std::mutex qmu_;
  std::queue<MrfcMessage> q_;
};

} // namespace ims::control
