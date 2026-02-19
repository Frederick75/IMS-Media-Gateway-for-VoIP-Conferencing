#pragma once
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <memory>
#include "ims/media/codec.hpp"

namespace ims::core {

struct MixerConfig {
  uint32_t frame_ms{20};
  uint32_t sample_rate_hz{8000};
  uint32_t channels{1};
  size_t max_queue_depth{50};

  size_t samples_per_frame() const {
    return static_cast<size_t>(sample_rate_hz * frame_ms / 1000) * channels;
  }
};

class MixerEngine {
 public:
  explicit MixerEngine(MixerConfig cfg);

  void set_codec(std::unique_ptr<ims::media::ICodec> c);

  void add_participant(const std::string& conf_id, const std::string& endpoint_id);
  void remove_participant(const std::string& conf_id, const std::string& endpoint_id);

  void push_encoded_frame(const std::string& conf_id, const std::string& endpoint_id,
                          ims::media::Bytes frame);

  // Generate per-participant mix-minus frames for a conference.
  // Call once per frame tick before popping frames.
  void tick_conference(const std::string& conf_id);

  // Last computed active speaker for a conference (endpoint_id). Empty if unknown.
  std::string active_speaker(const std::string& conf_id) const;

  bool pop_mixed_frame(const std::string& conf_id, const std::string& endpoint_id,
                       ims::media::Bytes& out);

 private:
  struct ConfState {
    std::unordered_set<std::string> participants;
    std::unordered_map<std::string, std::deque<ims::media::Pcm16>> in_pcm;
    std::unordered_map<std::string, ims::media::Pcm16> last_pcm;
    std::unordered_map<std::string, ims::media::Bytes> out_frames;
    std::string active_speaker_id;
  };

  MixerConfig cfg_;
  std::unique_ptr<ims::media::ICodec> codec_;
  mutable std::mutex mu_;
  std::unordered_map<std::string, ConfState> conf_;
};

} // namespace ims::core
