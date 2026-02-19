#include "ims/core/mixer_engine.hpp"
#include "ims/common/log.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace ims::media {
bool PcmPassthroughCodec::decode(const Bytes& in, Pcm16& out) {
  out.clear();
  if (in.size() % 2 != 0) return false;
  out.resize(in.size() / 2);
  for (size_t i = 0; i < out.size(); ++i) {
    uint16_t lo = in[2 * i];
    uint16_t hi = in[2 * i + 1];
    out[i] = static_cast<int16_t>(lo | (hi << 8));
  }
  return true;
}
bool PcmPassthroughCodec::encode(const Pcm16& in, Bytes& out) {
  out.resize(in.size() * 2);
  for (size_t i = 0; i < in.size(); ++i) {
    uint16_t v = static_cast<uint16_t>(in[i]);
    out[2 * i] = static_cast<uint8_t>(v & 0xff);
    out[2 * i + 1] = static_cast<uint8_t>((v >> 8) & 0xff);
  }
  return true;
}
} // namespace ims::media

namespace ims::core {

static inline int16_t sat16(int32_t v) {
  if (v > 32767) return 32767;
  if (v < -32768) return -32768;
  return static_cast<int16_t>(v);
}

static double rms_energy(const ims::media::Pcm16& pcm) {
  if (pcm.empty()) return 0.0;
  long double acc = 0.0;
  for (auto s : pcm) {
    const long double v = static_cast<long double>(s);
    acc += v * v;
  }
  acc /= static_cast<long double>(pcm.size());
  return static_cast<double>(std::sqrt(acc));
}

static ims::media::Pcm16 silence_pcm(size_t samples) {
  return ims::media::Pcm16(samples, 0);
}

static ims::media::Pcm16 plc_from_last(const ims::media::Pcm16& last, float att) {
  ims::media::Pcm16 out = last;
  for (auto& s : out) {
    const int32_t v = static_cast<int32_t>(static_cast<float>(s) * att);
    s = sat16(v);
  }
  return out;
}

MixerEngine::MixerEngine(MixerConfig cfg)
  : cfg_(cfg), codec_(std::make_unique<ims::media::PcmPassthroughCodec>()) {}

void MixerEngine::set_codec(std::unique_ptr<ims::media::ICodec> c) { codec_ = std::move(c); }

void MixerEngine::add_participant(const std::string& conf_id, const std::string& endpoint_id) {
  std::lock_guard<std::mutex> lk(mu_);
  auto& m = conf_[conf_id];
  m.participants.insert(endpoint_id);
}

void MixerEngine::remove_participant(const std::string& conf_id, const std::string& endpoint_id) {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = conf_.find(conf_id);
  if (it == conf_.end()) return;
  it->second.participants.erase(endpoint_id);
  it->second.in_pcm.erase(endpoint_id);
  it->second.last_pcm.erase(endpoint_id);
  it->second.out_frames.erase(endpoint_id);
  if (it->second.active_speaker_id == endpoint_id) it->second.active_speaker_id.clear();
}

void MixerEngine::push_encoded_frame(const std::string& conf_id, const std::string& endpoint_id,
                                    ims::media::Bytes frame) {
  const size_t samples = cfg_.samples_per_frame();
  ims::media::Pcm16 pcm;
  if (!codec_ || !codec_->decode(frame, pcm)) {
    // If decode fails, treat as silence.
    pcm = silence_pcm(samples);
  }
  if (pcm.size() < samples) pcm.resize(samples, 0);
  if (pcm.size() > samples) pcm.resize(samples);

  std::lock_guard<std::mutex> lk(mu_);
  auto& st = conf_[conf_id];
  auto& q = st.in_pcm[endpoint_id];
  if (q.size() >= cfg_.max_queue_depth) q.pop_front();
  q.push_back(std::move(pcm));
}

void MixerEngine::tick_conference(const std::string& conf_id) {
  const size_t samples = cfg_.samples_per_frame();

  std::lock_guard<std::mutex> lk(mu_);
  auto it = conf_.find(conf_id);
  if (it == conf_.end()) return;
  auto& st = it->second;
  if (st.participants.empty()) return;

  // Pull one PCM frame per participant (or PLC/silence).
  struct FrameRef { std::string id; ims::media::Pcm16 pcm; double energy{0}; bool is_real{false}; };
  std::vector<FrameRef> frames;
  frames.reserve(st.participants.size());

  for (const auto& pid : st.participants) {
    ims::media::Pcm16 pcm;
    bool is_real = false;

    auto qit = st.in_pcm.find(pid);
    if (qit != st.in_pcm.end() && !qit->second.empty()) {
      pcm = std::move(qit->second.front());
      qit->second.pop_front();
      is_real = true;
      st.last_pcm[pid] = pcm;
    } else {
      // PLC: use last frame with attenuation if we have one, otherwise silence.
      auto lit = st.last_pcm.find(pid);
      if (lit != st.last_pcm.end() && !lit->second.empty()) {
        pcm = plc_from_last(lit->second, 0.70f);
      } else {
        pcm = silence_pcm(samples);
      }
    }

    if (pcm.size() < samples) pcm.resize(samples, 0);
    if (pcm.size() > samples) pcm.resize(samples);

    frames.push_back(FrameRef{pid, std::move(pcm), 0.0, is_real});
  }

  // Active speaker selection: highest RMS among frames that came from real packets.
  double best_e = 0.0;
  std::string best_id;
  for (auto& f : frames) {
    f.energy = rms_energy(f.pcm);
    if (f.is_real && f.energy > best_e) {
      best_e = f.energy;
      best_id = f.id;
    }
  }
  st.active_speaker_id = best_id;

  // Sum all participant PCM into a 32-bit accumulator.
  std::vector<int32_t> sum_all(samples, 0);
  for (const auto& f : frames) {
    for (size_t i = 0; i < samples; ++i) sum_all[i] += static_cast<int32_t>(f.pcm[i]);
  }

  // Produce mix-minus per participant: sum_all - self.
  const int denom = static_cast<int>(std::max<size_t>(1, frames.size() - 1));
  for (const auto& target : frames) {
    ims::media::Pcm16 mm(samples, 0);
    for (size_t i = 0; i < samples; ++i) {
      const int32_t v = (sum_all[i] - static_cast<int32_t>(target.pcm[i])) / denom;
      mm[i] = sat16(v);
    }

    ims::media::Bytes enc;
    if (!codec_ || !codec_->encode(mm, enc)) continue;
    st.out_frames[target.id] = std::move(enc);
  }
}

std::string MixerEngine::active_speaker(const std::string& conf_id) const {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = conf_.find(conf_id);
  if (it == conf_.end()) return {};
  return it->second.active_speaker_id;
}

bool MixerEngine::pop_mixed_frame(const std::string& conf_id, const std::string& endpoint_id,
                                 ims::media::Bytes& out) {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = conf_.find(conf_id);
  if (it == conf_.end()) return false;
  auto& st = it->second;
  auto oit = st.out_frames.find(endpoint_id);
  if (oit == st.out_frames.end()) return false;
  out = std::move(oit->second);
  st.out_frames.erase(oit);
  return true;
}

} // namespace ims::core
