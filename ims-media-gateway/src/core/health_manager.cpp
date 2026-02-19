#include "ims/core/health_manager.hpp"
#include "ims/common/log.hpp"
#include "ims/common/clock.hpp"

namespace ims::core {

HealthManager::HealthManager(HealthConfig cfg, ims::common::Telemetry& tel)
  : cfg_(cfg), tel_(tel) {}

HealthManager::~HealthManager() { stop(); }

void HealthManager::start() {
  if (running_.exchange(true)) return;
  th_ = std::thread([this]{ loop(); });
  IMS_LOG_INFO("HealthManager started");
}

void HealthManager::stop() {
  if (!running_.exchange(false)) return;
  if (th_.joinable()) th_.join();
  IMS_LOG_INFO("HealthManager stopped");
}

void HealthManager::loop() {
  while (running_.load()) {
    tel_.set_gauge("process_rss_kb", static_cast<double>(ims::common::process_rss_kb()));
    tel_.set_gauge("cpu_cores", static_cast<double>(ims::common::cpu_cores()));
    IMS_LOG_DEBUG(std::string("telemetry: ") + tel_.snapshot_json());
    ims::common::sleep_for_ms(cfg_.publish_interval_ms);
  }
}

} // namespace ims::core
