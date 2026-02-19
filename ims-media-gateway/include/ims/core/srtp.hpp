#pragma once
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace ims::core {

// SRTP hook points. This repo ships with a null implementation (no SRTP).
// In production you would bind libsrtp2 (or vendor SRTP) and manage keys via IMS/MIKEY/SDES/DTLS-SRTP.
class ISrtpContext {
 public:
  virtual ~ISrtpContext() = default;

  // In-place transforms. Return false on authentication failure.
  virtual bool unprotect(std::vector<uint8_t>& /*packet*/) { return true; }
  virtual bool protect(std::vector<uint8_t>& /*packet*/) { return true; }
};

class NullSrtpContext final : public ISrtpContext {
 public:
  bool unprotect(std::vector<uint8_t>&) override { return true; }
  bool protect(std::vector<uint8_t>&) override { return true; }
};

} // namespace ims::core
