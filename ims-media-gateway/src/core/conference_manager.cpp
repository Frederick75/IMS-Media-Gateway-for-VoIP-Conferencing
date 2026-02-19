#include "ims/core/conference_manager.hpp"
#include "ims/common/log.hpp"
#include <random>

namespace ims::core {

static uint32_t rand_ssrc() {
  static thread_local std::mt19937 rng{std::random_device{}()};
  std::uniform_int_distribution<uint32_t> dist(1, 0xFFFFFFFFu);
  return dist(rng);
}

ConferenceManager::ConferenceManager(ResourceManager& rm, MixerEngine& mx, ims::common::Telemetry& tel)
  : rm_(rm), mx_(mx), tel_(tel) {}

ims::common::Status ConferenceManager::create_conference(const std::string& conf_id) {
  std::lock_guard<std::mutex> lk(mu_);
  if (confs_.find(conf_id) != confs_.end()) return ims::common::Status::Ok();
  if (confs_.size() >= rm_.limits().max_conferences) return ims::common::Status::Error("max conferences reached");
  confs_.emplace(conf_id, Conference{conf_id, {}});
  tel_.inc_counter("conf_created", 1);
  IMS_LOG_INFO("Conference created: " + conf_id);
  return ims::common::Status::Ok();
}

ims::common::Status ConferenceManager::add_participant(const std::string& conf_id, Endpoint ep) {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = confs_.find(conf_id);
  if (it == confs_.end()) return ims::common::Status::Error("unknown conf");
  if (it->second.participants.size() >= rm_.limits().max_participants_per_conf)
    return ims::common::Status::Error("max participants reached");

  if (it->second.participants.find(ep.id) != it->second.participants.end())
    return ims::common::Status::Ok();

  auto bid = rm_.allocate_bearer_id();
  if (!bid) return ims::common::Status::Error(bid.status.message);

  Bearer b;
  b.bearer_id = bid.value;
  b.ep = std::move(ep);
  b.ssrc = rand_ssrc();

  it->second.participants.emplace(b.ep.id, b);
  mx_.add_participant(conf_id, b.ep.id);
  tel_.inc_counter("conf_participant_added", 1);
  IMS_LOG_INFO("Conf " + conf_id + " add participant " + b.ep.id);
  return ims::common::Status::Ok();
}

ims::common::Status ConferenceManager::remove_participant(const std::string& conf_id, const std::string& endpoint_id) {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = confs_.find(conf_id);
  if (it == confs_.end()) return ims::common::Status::Ok();
  auto pit = it->second.participants.find(endpoint_id);
  if (pit == it->second.participants.end()) return ims::common::Status::Ok();
  rm_.release_bearer_id(pit->second.bearer_id);
  it->second.participants.erase(pit);
  mx_.remove_participant(conf_id, endpoint_id);
  tel_.inc_counter("conf_participant_removed", 1);
  IMS_LOG_INFO("Conf " + conf_id + " remove participant " + endpoint_id);
  return ims::common::Status::Ok();
}

ims::common::Status ConferenceManager::terminate_conference(const std::string& conf_id) {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = confs_.find(conf_id);
  if (it == confs_.end()) return ims::common::Status::Ok();
  for (const auto& [eid, b] : it->second.participants) {
    rm_.release_bearer_id(b.bearer_id);
    mx_.remove_participant(conf_id, eid);
  }
  confs_.erase(it);
  tel_.inc_counter("conf_terminated", 1);
  IMS_LOG_INFO("Conference terminated: " + conf_id);
  return ims::common::Status::Ok();
}

size_t ConferenceManager::conference_count() const {
  std::lock_guard<std::mutex> lk(mu_);
  return confs_.size();
}

std::vector<std::string> ConferenceManager::conference_ids_snapshot() const {
  std::lock_guard<std::mutex> lk(mu_);
  std::vector<std::string> ids;
  ids.reserve(confs_.size());
  for (const auto& [id, _] : confs_) ids.push_back(id);
  return ids;
}

std::unordered_map<std::string, Bearer> ConferenceManager::participants_snapshot(const std::string& conf_id) const {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = confs_.find(conf_id);
  if (it == confs_.end()) return {};
  return it->second.participants;
}

} // namespace ims::core
