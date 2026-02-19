#pragma once

#include <memory>
#include <string>
#include "ims/core/srtp.hpp"

namespace ims::core {

// Factory for a libsrtp2-backed SRTP context.
// The master key is the SRTP master key + salt in hex.
// For AES_CM_128_HMAC_SHA1_80 this is 30 bytes => 60 hex chars.
#ifdef IMS_USE_LIBSRTP2
std::shared_ptr<ISrtpContext> make_libsrtp2_context(const std::string& master_key_hex);
#else
inline std::shared_ptr<ISrtpContext> make_libsrtp2_context(const std::string&) {
  return std::make_shared<NullSrtpContext>();
}
#endif

} // namespace ims::core
