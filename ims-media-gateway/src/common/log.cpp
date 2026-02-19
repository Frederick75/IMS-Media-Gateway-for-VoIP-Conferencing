\
#include "ims/common/log.hpp"
#include "ims/common/clock.hpp"
#include <iostream>
#include <mutex>

namespace ims::common {
namespace {
std::mutex g_mu;
LogConfig g_cfg;
}

void log_init(LogConfig cfg) {
  std::lock_guard<std::mutex> lk(g_mu);
  g_cfg = cfg;
}

LogConfig log_config() {
  std::lock_guard<std::mutex> lk(g_mu);
  return g_cfg;
}

static const char* lvl_name(LogLevel l) {
  switch(l) {
    case LogLevel::trace: return "trace";
    case LogLevel::debug: return "debug";
    case LogLevel::info:  return "info";
    case LogLevel::warn:  return "warn";
    case LogLevel::error: return "error";
  }
  return "info";
}

static void json_escape_and_print(const std::string& s) {
  for (char c : s) {
    switch (c) {
      case '\"': std::cout << "\\\""; break;
      case '\\': std::cout << "\\\\"; break;
      case '\n': std::cout << "\\n"; break;
      case '\r': std::cout << "\\r"; break;
      case '\t': std::cout << "\\t"; break;
      default: std::cout << c; break;
    }
  }
}

void log_msg(LogLevel lvl, const char* file, int line, const std::string& msg) {
  LogConfig cfg;
  {
    std::lock_guard<std::mutex> lk(g_mu);
    cfg = g_cfg;
  }
  if (static_cast<uint8_t>(lvl) < static_cast<uint8_t>(cfg.level)) return;

  const auto ts = now_wall_ms();
  std::lock_guard<std::mutex> lk(g_mu);
  if (cfg.json) {
    std::cout << "{\"ts_ms\":" << ts
              << ",\"lvl\":\"" << lvl_name(lvl)
              << "\",\"file\":\"" << file
              << "\",\"line\":" << line
              << ",\"msg\":\"";
    json_escape_and_print(msg);
    std::cout << "\"}\n";
  } else {
    std::cout << ts << " [" << lvl_name(lvl) << "] " << file << ":" << line << " " << msg << "\n";
  }
}

} // namespace ims::common
