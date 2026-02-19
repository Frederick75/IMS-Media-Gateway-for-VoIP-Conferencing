#include "ims/control/tcp_mrfc_protocol.hpp"
#include "ims/common/log.hpp"
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstring>

namespace ims::control {

static std::string get_field_str(const std::string& s, const std::string& key) {
  // Very small JSON string extractor for flat objects with string values.
  // Accepts: "key":"value" (whitespace allowed)
  const std::string pat = "\"" + key + "\"";
  auto p = s.find(pat);
  if (p == std::string::npos) return {};
  p = s.find(':', p);
  if (p == std::string::npos) return {};
  p = s.find('"', p);
  if (p == std::string::npos) return {};
  auto e = s.find('"', p + 1);
  if (e == std::string::npos) return {};
  return s.substr(p + 1, e - (p + 1));
}

static int64_t get_field_i64(const std::string& s, const std::string& key, int64_t def = 0) {
  const std::string pat = "\"" + key + "\"";
  auto p = s.find(pat);
  if (p == std::string::npos) return def;
  p = s.find(':', p);
  if (p == std::string::npos) return def;
  // skip whitespace
  ++p;
  while (p < s.size() && (s[p] == ' ' || s[p] == '\t')) ++p;
  bool neg = false;
  if (p < s.size() && s[p] == '-') { neg = true; ++p; }
  int64_t v = 0;
  bool any = false;
  while (p < s.size() && s[p] >= '0' && s[p] <= '9') {
    any = true;
    v = v * 10 + (s[p] - '0');
    ++p;
  }
  if (!any) return def;
  return neg ? -v : v;
}

TcpMrfcProtocol::TcpMrfcProtocol(TcpMrfcConfig cfg) : cfg_(std::move(cfg)) {}
TcpMrfcProtocol::~TcpMrfcProtocol() { stop(); }

void TcpMrfcProtocol::start() {
  if (running_.exchange(true)) return;

  lfd_ = ::socket(AF_INET, SOCK_STREAM, 0);
  if (lfd_ < 0) throw std::runtime_error("socket() failed");
  int one = 1;
  ::setsockopt(lfd_, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(cfg_.listen_port);
  if (::inet_pton(AF_INET, cfg_.listen_ip.c_str(), &addr.sin_addr) != 1) {
    ::close(lfd_);
    lfd_ = -1;
    throw std::runtime_error("bad listen ip");
  }

  if (::bind(lfd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
    ::close(lfd_);
    lfd_ = -1;
    throw std::runtime_error("bind() failed");
  }

  if (::listen(lfd_, 16) != 0) {
    ::close(lfd_);
    lfd_ = -1;
    throw std::runtime_error("listen() failed");
  }

  th_ = std::thread([this]{ accept_loop(); });
  IMS_LOG_INFO("TcpMrfcProtocol listening on " + cfg_.listen_ip + ":" + std::to_string(cfg_.listen_port));
}

void TcpMrfcProtocol::stop() {
  if (!running_.exchange(false)) return;
  if (lfd_ >= 0) ::close(lfd_);
  lfd_ = -1;
  if (th_.joinable()) th_.join();
}

void TcpMrfcProtocol::accept_loop() {
  while (running_.load()) {
    sockaddr_in caddr{};
    socklen_t clen = sizeof(caddr);
    int cfd = ::accept(lfd_, reinterpret_cast<sockaddr*>(&caddr), &clen);
    if (cfd < 0) continue;
    std::thread([this, cfd]{ client_loop(cfd); }).detach();
  }
}

void TcpMrfcProtocol::client_loop(int cfd) {
  std::string buf;
  buf.reserve(4096);
  char tmp[512];
  while (running_.load()) {
    ssize_t n = ::recv(cfd, tmp, sizeof(tmp), 0);
    if (n <= 0) break;
    buf.append(tmp, tmp + n);

    while (true) {
      auto pos = buf.find('\n');
      if (pos == std::string::npos) break;
      std::string line = buf.substr(0, pos);
      buf.erase(0, pos + 1);
      if (line.empty()) continue;

      std::string err;
      auto msg = parse_json_line(line, err);
      if (!msg) {
        IMS_LOG_WARN("MRFC parse error: " + err + " line=" + line);
        continue;
      }
      {
        std::lock_guard<std::mutex> lk(qmu_);
        q_.push(*msg);
      }
    }
  }
  ::close(cfd);
}

bool TcpMrfcProtocol::receive(MrfcMessage& out) {
  std::lock_guard<std::mutex> lk(qmu_);
  if (q_.empty()) return false;
  out = q_.front();
  q_.pop();
  return true;
}

std::optional<MrfcMessage> TcpMrfcProtocol::parse_json_line(const std::string& line, std::string& err) {
  const auto cmd = get_field_str(line, "cmd");
  if (cmd.empty()) { err = "missing cmd"; return std::nullopt; }

  if (cmd == "CreateConference") {
    auto conf_id = get_field_str(line, "conf_id");
    if (conf_id.empty()) { err = "missing conf_id"; return std::nullopt; }
    return MrfcMessage{CreateConference{conf_id}};
  }
  if (cmd == "AddParticipant") {
    auto conf_id = get_field_str(line, "conf_id");
    auto endpoint_id = get_field_str(line, "endpoint_id");
    auto rtp_ip = get_field_str(line, "rtp_ip");
    auto rtp_port = static_cast<uint16_t>(get_field_i64(line, "rtp_port", 0));
    if (conf_id.empty() || endpoint_id.empty() || rtp_ip.empty() || rtp_port == 0) {
      err = "missing fields for AddParticipant";
      return std::nullopt;
    }
    return MrfcMessage{AddParticipant{conf_id, endpoint_id, rtp_ip, rtp_port}};
  }
  if (cmd == "RemoveParticipant") {
    auto conf_id = get_field_str(line, "conf_id");
    auto endpoint_id = get_field_str(line, "endpoint_id");
    if (conf_id.empty() || endpoint_id.empty()) { err = "missing fields"; return std::nullopt; }
    return MrfcMessage{RemoveParticipant{conf_id, endpoint_id}};
  }
  if (cmd == "TerminateConference") {
    auto conf_id = get_field_str(line, "conf_id");
    if (conf_id.empty()) { err = "missing conf_id"; return std::nullopt; }
    return MrfcMessage{TerminateConference{conf_id}};
  }
  if (cmd == "CreateCall") {
    auto call_id = get_field_str(line, "call_id");
    auto a_ip = get_field_str(line, "a_ip");
    auto b_ip = get_field_str(line, "b_ip");
    auto a_port = static_cast<uint16_t>(get_field_i64(line, "a_port", 0));
    auto b_port = static_cast<uint16_t>(get_field_i64(line, "b_port", 0));
    if (call_id.empty() || a_ip.empty() || b_ip.empty() || a_port==0 || b_port==0) {
      err = "missing fields for CreateCall";
      return std::nullopt;
    }
    return MrfcMessage{CreateCall{call_id, a_ip, a_port, b_ip, b_port}};
  }
  if (cmd == "TerminateCall") {
    auto call_id = get_field_str(line, "call_id");
    if (call_id.empty()) { err = "missing call_id"; return std::nullopt; }
    return MrfcMessage{TerminateCall{call_id}};
  }

  err = "unknown cmd";
  return std::nullopt;
}

} // namespace ims::control
