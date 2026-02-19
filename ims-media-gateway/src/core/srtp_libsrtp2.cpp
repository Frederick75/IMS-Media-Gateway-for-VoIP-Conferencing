#include "ims/core/srtp_libsrtp2.hpp"

#ifdef IMS_USE_LIBSRTP2

#include "ims/common/log.hpp"
#include <mutex>
#include <stdexcept>
#include <vector>
#include <cctype>

// Prefer libsrtp2 header path.
#if __has_include(<srtp2/srtp.h>)
  #include <srtp2/srtp.h>
#elif __has_include(<srtp/srtp.h>)
  #include <srtp/srtp.h>
#else
  #error "libsrtp2 headers not found"
#endif

namespace ims::core {

static std::vector<uint8_t> hex_to_bytes(const std::string& hex) {
  auto hexval = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    return -1;
  };

  std::string s;
  s.reserve(hex.size());
  for (char c : hex) if (!std::isspace(static_cast<unsigned char>(c))) s.push_back(c);

  if (s.size() % 2 != 0) throw std::runtime_error("SRTP key hex length must be even");
  std::vector<uint8_t> out(s.size() / 2);
  for (size_t i = 0; i < out.size(); ++i) {
    int hi = hexval(s[2 * i]);
    int lo = hexval(s[2 * i + 1]);
    if (hi < 0 || lo < 0) throw std::runtime_error("SRTP key hex contains non-hex characters");
    out[i] = static_cast<uint8_t>((hi << 4) | lo);
  }
  return out;
}

class Libsrtp2Context final : public ISrtpContext {
 public:
  explicit Libsrtp2Context(std::vector<uint8_t> master_key)
      : master_key_(std::move(master_key)) {
    init_libsrtp_once();
    setup();
  }

  ~Libsrtp2Context() override {
    if (in_) srtp_dealloc(in_);
    if (out_) srtp_dealloc(out_);
  }

  bool unprotect(std::vector<uint8_t>& packet) override {
    if (!in_) return true;
    int len = static_cast<int>(packet.size());
    const srtp_err_status_t st = srtp_unprotect(in_, packet.data(), &len);
    if (st != srtp_err_status_ok) return false;
    packet.resize(static_cast<size_t>(len));
    return true;
  }

  bool protect(std::vector<uint8_t>& packet) override {
    if (!out_) return true;
    // SRTP auth tag may extend packet size. Reserve a bit.
    packet.resize(packet.size() + 64);
    int len = static_cast<int>(packet.size());
    const srtp_err_status_t st = srtp_protect(out_, packet.data(), &len);
    if (st != srtp_err_status_ok) return false;
    packet.resize(static_cast<size_t>(len));
    return true;
  }

 private:
  static void init_libsrtp_once() {
    static std::once_flag once;
    std::call_once(once, [] {
      const srtp_err_status_t st = srtp_init();
      if (st != srtp_err_status_ok) {
        throw std::runtime_error("libsrtp2: srtp_init failed");
      }
    });
  }

  void setup() {
    // AES_CM_128_HMAC_SHA1_80 expects 30-byte master key+salt.
    if (master_key_.size() != 30) {
      throw std::runtime_error("libsrtp2: master key+salt must be 30 bytes (60 hex chars)");
    }

    srtp_policy_t in_pol{};
    srtp_policy_t out_pol{};

    // Crypto policies
    srtp_crypto_policy_set_aes_cm_128_hmac_sha1_80(&in_pol.rtp);
    srtp_crypto_policy_set_aes_cm_128_hmac_sha1_80(&out_pol.rtp);
    srtp_crypto_policy_set_aes_cm_128_hmac_sha1_80(&in_pol.rtcp);
    srtp_crypto_policy_set_aes_cm_128_hmac_sha1_80(&out_pol.rtcp);

    in_pol.ssrc.type = ssrc_any_inbound;
    out_pol.ssrc.type = ssrc_any_outbound;

    in_pol.key = master_key_.data();
    out_pol.key = master_key_.data();

    in_pol.next = nullptr;
    out_pol.next = nullptr;

    auto st = srtp_create(&in_, &in_pol);
    if (st != srtp_err_status_ok) throw std::runtime_error("libsrtp2: srtp_create inbound failed");

    st = srtp_create(&out_, &out_pol);
    if (st != srtp_err_status_ok) throw std::runtime_error("libsrtp2: srtp_create outbound failed");

    IMS_LOG_INFO("libsrtp2 enabled (AES_CM_128_HMAC_SHA1_80, any_ssrc)");
  }

  std::vector<uint8_t> master_key_;
  srtp_t in_{nullptr};
  srtp_t out_{nullptr};
};

std::shared_ptr<ISrtpContext> make_libsrtp2_context(const std::string& master_key_hex) {
  try {
    return std::make_shared<Libsrtp2Context>(hex_to_bytes(master_key_hex));
  } catch (const std::exception& e) {
    IMS_LOG_ERROR(std::string("make_libsrtp2_context failed: ") + e.what());
    return std::make_shared<NullSrtpContext>();
  }
}

} // namespace ims::core

#endif // IMS_USE_LIBSRTP2
