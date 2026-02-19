#pragma once
#include <cstdint>
#include <chrono>

namespace ims::common {
  uint64_t now_mono_ns();
  uint64_t now_wall_ms();
  void sleep_for_ms(uint32_t ms);
} // namespace ims::common
