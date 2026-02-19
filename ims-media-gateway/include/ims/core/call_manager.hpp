#pragma once
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>
#include "ims/common/result.hpp"
#include "ims/common/telemetry.hpp"
#include "ims/core/bearer.hpp"
#include "ims/core/resource_manager.hpp"

namespace ims::core {

struct Call {
  std::string id;
  Bearer a;
  Bearer b;
};

class CallManager {
 public:
  CallManager(ResourceManager& rm, ims::common::Telemetry& tel);

  ims::common::Status create_call(const std::string& call_id, Endpoint a, Endpoint b);
  ims::common::Status terminate_call(const std::string& call_id);

  size_t call_count() const;

  std::vector<std::string> call_ids_snapshot() const;
  std::optional<Call> call_snapshot(const std::string& call_id) const;

  template <typename Fn>
  void visit_call(const std::string& call_id, Fn&& fn);

 private:
  ResourceManager& rm_;
  ims::common::Telemetry& tel_;
  mutable std::mutex mu_;
  std::unordered_map<std::string, Call> calls_;
};

template <typename Fn>
void CallManager::visit_call(const std::string& call_id, Fn&& fn) {
  std::lock_guard<std::mutex> lk(mu_);
  auto it = calls_.find(call_id);
  if (it == calls_.end()) return;
  fn(it->second);
}

} // namespace ims::core
