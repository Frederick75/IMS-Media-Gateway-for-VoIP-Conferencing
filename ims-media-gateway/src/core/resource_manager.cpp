#include "ims/core/resource_manager.hpp"

namespace ims::core {

ResourceManager::ResourceManager(ResourceLimits lim) : lim_(lim) {}

ims::common::Result<uint16_t> ResourceManager::allocate_rtp_port() {
  std::lock_guard<std::mutex> lk(mu_);
  for (uint32_t p = lim_.rtp_port_range_start; p <= lim_.rtp_port_range_end; ++p) {
    uint16_t port = static_cast<uint16_t>(p);
    if (used_ports_.insert(port).second) {
      return ims::common::Result<uint16_t>::Ok(port);
    }
  }
  return ims::common::Result<uint16_t>::Error("no free RTP ports");
}

void ResourceManager::release_rtp_port(uint16_t port) {
  std::lock_guard<std::mutex> lk(mu_);
  used_ports_.erase(port);
}

ims::common::Result<uint32_t> ResourceManager::allocate_bearer_id() {
  std::lock_guard<std::mutex> lk(mu_);
  for (uint32_t i=0;i<1000000;++i) {
    uint32_t id = next_bearer_++;
    if (id == 0) id = next_bearer_++;
    if (used_bearers_.insert(id).second) return ims::common::Result<uint32_t>::Ok(id);
  }
  return ims::common::Result<uint32_t>::Error("no free bearer ids");
}

void ResourceManager::release_bearer_id(uint32_t id) {
  std::lock_guard<std::mutex> lk(mu_);
  used_bearers_.erase(id);
}

} // namespace ims::core
