#pragma once
#include <cstdint>
#include <vector>

namespace ims::core {

#pragma pack(push, 1)
struct RtpHeader {
  uint8_t vpxcc{0x80}; // V=2
  uint8_t mpt{0};      // M + PT
  uint16_t seq{0};
  uint32_t ts{0};
  uint32_t ssrc{0};
};
#pragma pack(pop)

struct RtpPacket {
  RtpHeader hdr{};
  std::vector<uint8_t> payload;
};

} // namespace ims::core
