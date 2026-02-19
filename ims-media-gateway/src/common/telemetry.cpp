\
#include "ims/common/telemetry.hpp"
#include "ims/common/clock.hpp"
#include <sstream>

namespace ims::common {

void Telemetry::inc_counter(const std::string& name, uint64_t by) {
  std::lock_guard<std::mutex> lk(mu_);
  counters_[name] += by;
}

void Telemetry::set_gauge(const std::string& name, double value) {
  std::lock_guard<std::mutex> lk(mu_);
  gauges_[name] = value;
}

std::string Telemetry::snapshot_json() const {
  std::lock_guard<std::mutex> lk(mu_);
  std::ostringstream os;
  os << "{";
  os << "\"ts_ms\":" << now_wall_ms() << ",";
  os << "\"counters\":{";
  bool first=true;
  for (const auto& kv : counters_) {
    if (!first) os << ",";
    first=false;
    os << "\"" << kv.first << "\":" << kv.second;
  }
  os << "},\"gauges\":{";
  first=true;
  for (const auto& kv : gauges_) {
    if (!first) os << ",";
    first=false;
    os << "\"" << kv.first << "\":" << kv.second;
  }
  os << "}}";
  return os.str();
}

} // namespace ims::common
