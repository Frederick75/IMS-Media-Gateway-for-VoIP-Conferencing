#pragma once
#include <cstdint>
#include <vector>
#include <memory>

namespace ims::media {

// PCM: signed 16-bit little endian, mono/stereo interleaved
using Pcm16 = std::vector<int16_t>;
using Bytes = std::vector<uint8_t>;

class ICodec {
 public:
  virtual ~ICodec() = default;
  virtual bool decode(const Bytes& in, Pcm16& out) = 0;
  virtual bool encode(const Pcm16& in, Bytes& out) = 0;
};

// A reference passthrough codec for labs/tests (treats payload as raw PCM16LE).
class PcmPassthroughCodec final : public ICodec {
 public:
  bool decode(const Bytes& in, Pcm16& out) override;
  bool encode(const Pcm16& in, Bytes& out) override;
};

} // namespace ims::media
