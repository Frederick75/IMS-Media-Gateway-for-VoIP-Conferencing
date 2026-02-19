#pragma once
#include <atomic>
#include <thread>
#include "ims/common/telemetry.hpp"
#include "ims/common/os.hpp"

namespace ims::core {

struct HealthConfig {
  uint32_t publish_interval_ms{2000};
};

class HealthManager {
 public:
  HealthManager(HealthConfig cfg, ims::common::Telemetry& tel);
  ~HealthManager();

  void start();
  void stop();

 private:
  void loop();
  HealthConfig cfg_;
  ims::common::Telemetry& tel_;
  std::thread th_;
  std::atomic<bool> running_{false};
};

} // namespace ims::core
