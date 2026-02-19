#include "ims/core/jitter_buffer.hpp"
#include <algorithm>
#include <cstring>

namespace ims::core {

// Sequence comparison with wrap-around (RFC 3550 style).
bool JitterBuffer::seq_less(uint16_t a, uint16_t b) {
  return static_cast<int16_t>(a - b) < 0;
}

static inline uint16_t delay_packets(const JitterBuffer::Config& c) {
  const uint16_t frame = std::max<uint16_t>(1, c.frame_ms);
  const uint16_t pkts = static_cast<uint16_t>(std::max<int>(1, (c.playout_delay_ms + frame - 1) / frame));
  return pkts;
}

static std::vector<uint8_t> make_silence(uint16_t bytes) {
  return std::vector<uint8_t>(static_cast<size_t>(bytes), 0);
}

static std::vector<uint8_t> plc_attenuate_pcm16(const std::vector<uint8_t>& in, float att) {
  // Treat payload as little-endian PCM16.
  if (in.size() % 2 != 0) return in;
  std::vector<uint8_t> out(in.size());
  const size_t samples = in.size() / 2;
  for (size_t i = 0; i < samples; ++i) {
    int16_t s = 0;
    std::memcpy(&s, &in[i * 2], 2);
    const int32_t v = static_cast<int32_t>(static_cast<float>(s) * att);
    const int16_t o = static_cast<int16_t>(std::max<int32_t>(-32768, std::min<int32_t>(32767, v)));
    std::memcpy(&out[i * 2], &o, 2);
  }
  return out;
}

void JitterBuffer::reset() {
  started_ = false;
  playout_started_ = false;
  buf_.clear();
  last_good_.clear();
  loss_run_ = 0;
}

void JitterBuffer::push(uint16_t seq, std::vector<uint8_t> payload) {
  if (!started_) {
    started_ = true;
    playout_started_ = false;
    play_seq_ = seq;
    loss_run_ = 0;
  }

  // Drop if too late behind playhead
  if (seq_less(seq, static_cast<uint16_t>(play_seq_ - cfg_.max_late_packets))) {
    return;
  }

  // Insert if not duplicate
  if (buf_.find(seq) == buf_.end()) {
    buf_.emplace(seq, std::move(payload));
    // Trim oldest if over capacity
    while (buf_.size() > cfg_.max_buffer_packets) {
      buf_.erase(buf_.begin());
    }
  }
}

std::optional<std::vector<uint8_t>> JitterBuffer::pop_tick() {
  if (!started_) return std::nullopt;

  // Delay playout until we have buffered enough.
  if (!playout_started_) {
    if (buf_.size() < delay_packets(cfg_)) return std::nullopt;
    playout_started_ = true;
  }

  // Produce exactly one frame per tick.
  auto it = buf_.find(play_seq_);
  std::vector<uint8_t> out;
  if (it != buf_.end()) {
    out = std::move(it->second);
    buf_.erase(it);
    last_good_ = out;
    loss_run_ = 0;
  } else {
    ++loss_run_;
    if (!last_good_.empty() && loss_run_ <= cfg_.max_plc_frames) {
      out = plc_attenuate_pcm16(last_good_, cfg_.plc_attenuation);
    } else {
      const uint16_t bytes = !last_good_.empty()
        ? static_cast<uint16_t>(last_good_.size())
        : cfg_.payload_bytes_per_frame;
      out = make_silence(bytes);
    }
  }

  ++play_seq_;
  return out;
}

} // namespace ims::core
