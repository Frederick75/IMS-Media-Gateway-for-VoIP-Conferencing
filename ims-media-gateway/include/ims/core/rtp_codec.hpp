#pragma once
#include <cstdint>
#include <string>
#include <vector>
#include "ims/core/rtp.hpp"

namespace ims::core {

struct RtpParseResult {
  bool ok{false};
  std::string error;
};

// Basic RTP v2 parser/serializer (no extensions, no CSRC list support beyond skipping).
RtpParseResult rtp_parse(const uint8_t* data, size_t len, RtpPacket& out);

// Serialize RTP header + payload into out buffer.
void rtp_serialize(const RtpPacket& pkt, std::vector<uint8_t>& out);

} // namespace ims::core
