#pragma once
#include <cstdint>
#include <mutex>
#include <unordered_map>
#include <unordered_set>
#include <optional>
#include "ims/core/bearer.hpp"
#include "ims/common/result.hpp"

namespace ims::core {

struct ResourceLimits {
  uint32_t max_calls{2000};
  uint32_t max_conferences{500};
  uint32_t max_participants_per_conf{64};
  uint16_t rtp_port_range_start{40000};
  uint16_t rtp_port_range_end{49999};
};

class ResourceManager {
 public:
  explicit ResourceManager(ResourceLimits lim);

  ims::common::Result<uint16_t> allocate_rtp_port();
  void release_rtp_port(uint16_t port);

  ims::common::Result<uint32_t> allocate_bearer_id();
  void release_bearer_id(uint32_t id);

  const ResourceLimits& limits() const { return lim_; }

 private:
  ResourceLimits lim_;
  mutable std::mutex mu_;
  uint32_t next_bearer_{1};
  std::unordered_set<uint16_t> used_ports_;
  std::unordered_set<uint32_t> used_bearers_;
};

} // namespace ims::core
