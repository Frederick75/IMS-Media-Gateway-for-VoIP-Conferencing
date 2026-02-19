#include "ims/core/call_manager.hpp"
#include "ims/common/log.hpp"
#include <random>

namespace ims::core {

static uint32_t rand_ssrc2() {
  static thread_local std::mt19937 rng{std::random_device{}()};
  std::uniform_int_distribution<uint32_t> dist(1, 0xFFFFFFFFu);
  return dist(rng);
}

CallManager::CallManager(ResourceManager& rm, ims::common::Telemetry& tel) : rm_(rm), tel_(tel) {}

ims::common::Status CallManager::create_call(const std::string& call_id, Endpoint a, Endpoint b) {
  std::lock_guard<std::mutex> lk(mu_);
  if (calls_.find(call_id) != calls_.end()) return ims::common::Status::Ok();
  if (calls_.size() >= rm_.limits().max_calls) return ims::common::Status::Error("max calls reached");

  auto bid_a = rm_.allocate_bearer_id();
  auto bid_b = rm_.allocate_bearer_id();
  if (!bid_a) return ims::common::Status::Error(bid_a.status.message);
  if (!bid_b) { rm_.release_bearer_id(bid_a.value); return ims::common::Status::Error(bid_b.status.message); }

  Call c;
  c.id = call_id;
  c.a = Bearer{bid_a.value, std::move(a), rand_ssrc2(), 0, 0, 0};
  c.b = Bearer{bid_b.value, std::move(b), rand_ssrc2(), 0, 0, 0};

  calls_.emplace(call_id, c);
  tel_.inc_counter("call_created", 1);
  IMS_LOG_INFO("Call created: " + call_id);
  return ims::common::Status::Ok();
}

ims::common::Status CallManager::terminate_call(const std::string& call_id) {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = calls_.find(call_id);
  if (it == calls_.end()) return ims::common::Status::Ok();
  rm_.release_bearer_id(it->second.a.bearer_id);
  rm_.release_bearer_id(it->second.b.bearer_id);
  calls_.erase(it);
  tel_.inc_counter("call_terminated", 1);
  IMS_LOG_INFO("Call terminated: " + call_id);
  return ims::common::Status::Ok();
}

size_t CallManager::call_count() const {
  std::lock_guard<std::mutex> lk(mu_);
  return calls_.size();
}

std::vector<std::string> CallManager::call_ids_snapshot() const {
  std::lock_guard<std::mutex> lk(mu_);
  std::vector<std::string> ids;
  ids.reserve(calls_.size());
  for (const auto& [id, _] : calls_) ids.push_back(id);
  return ids;
}

std::optional<Call> CallManager::call_snapshot(const std::string& call_id) const {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = calls_.find(call_id);
  if (it == calls_.end()) return std::nullopt;
  return it->second;
}

} // namespace ims::core
