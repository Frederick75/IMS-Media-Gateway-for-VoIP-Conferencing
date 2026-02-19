#pragma once
#include <cstdint>
#include <string>
#include "ims/common/result.hpp"

namespace ims::common {

struct UdpSocket {
  int fd{-1};
};

Result<UdpSocket> udp_bind(const std::string& ip, uint16_t port, bool nonblock=true);
common::Status udp_set_rcvbuf(int fd, int bytes);
common::Status udp_set_sndbuf(int fd, int bytes);

} // namespace ims::common
