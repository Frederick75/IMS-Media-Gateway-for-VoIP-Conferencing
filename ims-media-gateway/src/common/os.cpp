#include "ims/common/os.hpp"
#include <unistd.h>
#include <fstream>
#include <string>

namespace ims::common {

uint32_t cpu_cores() {
  long n = ::sysconf(_SC_NPROCESSORS_ONLN);
  return n > 0 ? static_cast<uint32_t>(n) : 1;
}

uint64_t process_rss_kb() {
  std::ifstream in("/proc/self/status");
  std::string line;
  while (std::getline(in, line)) {
    if (line.rfind("VmRSS:", 0) == 0) {
      // VmRSS:   12345 kB
      auto pos = line.find_first_of("0123456789");
      if (pos != std::string::npos) {
        return static_cast<uint64_t>(std::stoull(line.substr(pos)));
      }
    }
  }
  return 0;
}

} // namespace ims::common
