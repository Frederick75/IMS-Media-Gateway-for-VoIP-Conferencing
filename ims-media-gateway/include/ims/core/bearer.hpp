#pragma once
#include <cstdint>
#include <string>

namespace ims::core {

struct Endpoint {
  std::string id;
  std::string ip;
  uint16_t port{0};
};

// Bearer holds addressing + RTP stream state for a call-leg / participant.
struct Bearer {
  uint32_t bearer_id{0};
  Endpoint ep;

  // RTP state
  uint32_t ssrc{0};
  uint8_t payload_type{0};
  uint16_t tx_seq{0};
  uint32_t tx_ts{0};
};

} // namespace ims::core
