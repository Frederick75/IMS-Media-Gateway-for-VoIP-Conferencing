#pragma once
#include <cstdint>
#include <mutex>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>
#include "ims/common/result.hpp"
#include "ims/common/telemetry.hpp"
#include "ims/core/bearer.hpp"
#include "ims/core/resource_manager.hpp"
#include "ims/core/mixer_engine.hpp"

namespace ims::core {

struct Conference {
  std::string id;
  std::unordered_map<std::string, Bearer> participants; // endpoint_id -> bearer
};

class ConferenceManager {
 public:
  ConferenceManager(ResourceManager& rm, MixerEngine& mx, ims::common::Telemetry& tel);

  ims::common::Status create_conference(const std::string& conf_id);
  ims::common::Status add_participant(const std::string& conf_id, Endpoint ep);
  ims::common::Status remove_participant(const std::string& conf_id, const std::string& endpoint_id);
  ims::common::Status terminate_conference(const std::string& conf_id);

  size_t conference_count() const;

  // Control-plane safe snapshot for scheduler.
  std::vector<std::string> conference_ids_snapshot() const;

  // For media plane: iterate participants for mixing/transmit
  std::unordered_map<std::string, Bearer> participants_snapshot(const std::string& conf_id) const;

  template <typename Fn>
  void visit_participants(const std::string& conf_id, Fn&& fn);

 private:
  ResourceManager& rm_;
  MixerEngine& mx_;
  ims::common::Telemetry& tel_;
  mutable std::mutex mu_;
  std::unordered_map<std::string, Conference> confs_;
};

template <typename Fn>
void ConferenceManager::visit_participants(const std::string& conf_id, Fn&& fn) {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = confs_.find(conf_id);
  if (it == confs_.end()) return;
  for (auto& kv : it->second.participants) fn(kv.first, kv.second);
}

} // namespace ims::core
