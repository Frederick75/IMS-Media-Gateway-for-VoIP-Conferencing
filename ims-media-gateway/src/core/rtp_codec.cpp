#include "ims/core/rtp_codec.hpp"
#include <arpa/inet.h>
#include <cstring>

namespace ims::core {

RtpParseResult rtp_parse(const uint8_t* data, size_t len, RtpPacket& out) {
  if (!data || len < sizeof(RtpHeader)) return {false, "short packet"};

  RtpHeader hdr{};
  std::memcpy(&hdr, data, sizeof(RtpHeader));

  const uint8_t v = (hdr.vpxcc >> 6) & 0x03;
  const uint8_t cc = (hdr.vpxcc & 0x0F);
  const bool x = (hdr.vpxcc & 0x10) != 0;

  if (v != 2) return {false, "bad RTP version"};

  size_t off = sizeof(RtpHeader);
  // Skip CSRC list
  size_t csrc_bytes = static_cast<size_t>(cc) * 4;
  if (len < off + csrc_bytes) return {false, "short CSRC"};
  off += csrc_bytes;

  // Skip extension header if X=1 (RFC 3550)
  if (x) {
    if (len < off + 4) return {false, "short extension header"};
    // 16-bit defined by profile, 16-bit length in 32-bit words
    uint16_t ext_len_words = 0;
    std::memcpy(&ext_len_words, data + off + 2, sizeof(uint16_t));
    ext_len_words = ntohs(ext_len_words);
    off += 4;
    size_t ext_bytes = static_cast<size_t>(ext_len_words) * 4;
    if (len < off + ext_bytes) return {false, "short extension"};
    off += ext_bytes;
  }

  // Network -> host for multi-byte fields
  out.hdr = hdr;
  out.hdr.seq = ntohs(hdr.seq);
  out.hdr.ts = ntohl(hdr.ts);
  out.hdr.ssrc = ntohl(hdr.ssrc);

  out.payload.assign(data + off, data + len);
  return {true, {}};
}

void rtp_serialize(const RtpPacket& pkt, std::vector<uint8_t>& out) {
  out.resize(sizeof(RtpHeader) + pkt.payload.size());
  RtpHeader h = pkt.hdr;
  h.seq = htons(pkt.hdr.seq);
  h.ts = htonl(pkt.hdr.ts);
  h.ssrc = htonl(pkt.hdr.ssrc);
  std::memcpy(out.data(), &h, sizeof(RtpHeader));
  if (!pkt.payload.empty()) {
    std::memcpy(out.data() + sizeof(RtpHeader), pkt.payload.data(), pkt.payload.size());
  }
}

} // namespace ims::core
