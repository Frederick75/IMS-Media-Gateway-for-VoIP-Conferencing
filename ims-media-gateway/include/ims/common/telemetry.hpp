#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <mutex>

namespace ims::common {

class Telemetry {
 public:
  void inc_counter(const std::string& name, uint64_t by=1);
  void set_gauge(const std::string& name, double value);
  std::string snapshot_json() const;

 private:
  mutable std::mutex mu_;
  std::unordered_map<std::string, uint64_t> counters_;
  std::unordered_map<std::string, double> gauges_;
};

} // namespace ims::common
