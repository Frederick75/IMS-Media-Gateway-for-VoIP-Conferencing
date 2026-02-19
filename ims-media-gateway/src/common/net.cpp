#include "ims/common/net.hpp"
#include "ims/common/log.hpp"
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#include <cstring>

namespace ims::common {

static Status set_nonblock(int fd) {
  int flags = fcntl(fd, F_GETFL, 0);
  if (flags < 0) return Status::Error("fcntl getfl failed");
  if (fcntl(fd, F_SETFL, flags | O_NONBLOCK) < 0) return Status::Error("fcntl setfl failed");
  return Status::Ok();
}

Result<UdpSocket> udp_bind(const std::string& ip, uint16_t port, bool nonblock) {
  int fd = ::socket(AF_INET, SOCK_DGRAM, 0);
  if (fd < 0) return Result<UdpSocket>::Error("socket() failed");

  int one = 1;
  ::setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port);
  if (::inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1) {
    ::close(fd);
    return Result<UdpSocket>::Error("inet_pton failed for " + ip);
  }
  if (::bind(fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
    ::close(fd);
    return Result<UdpSocket>::Error("bind failed on " + ip + ":" + std::to_string(port));
  }
  if (nonblock) {
    auto st = set_nonblock(fd);
    if (!st.ok) {
      ::close(fd);
      return Result<UdpSocket>::Error(st.message);
    }
  }
  IMS_LOG_INFO("UDP bind " + ip + ":" + std::to_string(port));
  return Result<UdpSocket>::Ok(UdpSocket{fd});
}

Status udp_set_rcvbuf(int fd, int bytes) {
  if (::setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &bytes, sizeof(bytes)) < 0) {
    return Status::Error("setsockopt SO_RCVBUF failed");
  }
  return Status::Ok();
}

Status udp_set_sndbuf(int fd, int bytes) {
  if (::setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &bytes, sizeof(bytes)) < 0) {
    return Status::Error("setsockopt SO_SNDBUF failed");
  }
  return Status::Ok();
}

} // namespace ims::common
