#pragma once
#include <atomic>
#include <cstdint>
#include <string>

namespace ims::common {

enum class LogLevel : uint8_t { trace=0, debug=1, info=2, warn=3, error=4 };

struct LogConfig {
  LogLevel level{LogLevel::info};
  bool json{false};
};

void log_init(LogConfig cfg);
LogConfig log_config();

void log_msg(LogLevel lvl, const char* file, int line, const std::string& msg);

} // namespace ims::common

#define IMS_LOG_TRACE(msg) ::ims::common::log_msg(::ims::common::LogLevel::trace, __FILE__, __LINE__, (msg))
#define IMS_LOG_DEBUG(msg) ::ims::common::log_msg(::ims::common::LogLevel::debug, __FILE__, __LINE__, (msg))
#define IMS_LOG_INFO(msg)  ::ims::common::log_msg(::ims::common::LogLevel::info,  __FILE__, __LINE__, (msg))
#define IMS_LOG_WARN(msg)  ::ims::common::log_msg(::ims::common::LogLevel::warn,  __FILE__, __LINE__, (msg))
#define IMS_LOG_ERROR(msg) ::ims::common::log_msg(::ims::common::LogLevel::error, __FILE__, __LINE__, (msg))
