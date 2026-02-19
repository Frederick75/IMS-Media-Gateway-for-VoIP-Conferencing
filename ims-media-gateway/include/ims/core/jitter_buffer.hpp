#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

namespace ims::core {

// Very small RTP jitter buffer suitable for labs.
// - Buffers packets by sequence number
// - Releases in-order payloads after target_delay packets are buffered
// - Drops duplicates and packets too far behind the playhead
class JitterBuffer {
 public:
  struct Config {
    // Frame cadence used to translate delay_ms -> delay_packets.
    uint16_t frame_ms{20};

    // Playout delay in milliseconds (how long we buffer before starting playout).
    // Typical: 40-120ms depending on network.
    uint16_t playout_delay_ms{60};

    // Expected payload size for one frame (used for PLC/silence fill).
    // For PCM16 8kHz mono @20ms -> 160 samples -> 320 bytes.
    uint16_t payload_bytes_per_frame{320};

    // Buffer bounds and late drop threshold.
    uint16_t max_buffer_packets{256};
    uint16_t max_late_packets{200};

    // Packet loss concealment: repeat last good frame with attenuation for up to N frames.
    uint16_t max_plc_frames{3};
    float plc_attenuation{0.70f};
  };

  JitterBuffer() : cfg_(Config{}) {}
  explicit JitterBuffer(Config cfg) : cfg_(cfg) {}

  void reset();

  // Push an RTP payload keyed by seq.
  void push(uint16_t seq, std::vector<uint8_t> payload);

  // Pop one payload per playout tick.
  // - Returns std::nullopt until playout starts (buffered >= playout_delay_ms)
  // - After start, returns a payload every call; missing packets are PLC/silence-filled.
  std::optional<std::vector<uint8_t>> pop_tick();

  size_t size() const { return buf_.size(); }

 private:
  static bool seq_less(uint16_t a, uint16_t b);

  Config cfg_;
  bool started_{false};
  bool playout_started_{false};
  uint16_t play_seq_{0};
  std::map<uint16_t, std::vector<uint8_t>> buf_;

  // PLC state
  std::vector<uint8_t> last_good_;
  uint16_t loss_run_{0};
};

} // namespace ims::core
