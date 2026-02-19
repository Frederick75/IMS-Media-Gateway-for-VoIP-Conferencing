#pragma once
#include <cstdint>
#include <string>
#include <unordered_map>
#include <optional>
#include <variant>
#include "ims/common/result.hpp"

namespace ims::common {

// Minimal JSON reader for the bundled config (supports objects/strings/numbers/bools).
class Config {
 public:
  using Value = std::variant<std::nullptr_t, bool, int64_t, double, std::string>;
  using Object = std::unordered_map<std::string, Config>;

  Config() = default;
  explicit Config(Object obj) : obj_(std::move(obj)) {}

  bool has(const std::string& key) const;
  const Config& at(const std::string& key) const;

  // leaf accessors
  bool is_leaf() const { return leaf_.has_value(); }
  const Value& leaf() const;

  std::string get_string(const std::string& key, const std::string& def) const;
  int64_t get_i64(const std::string& key, int64_t def) const;
  double get_f64(const std::string& key, double def) const;
  bool get_bool(const std::string& key, bool def) const;

  static Result<Config> load_json_file(const std::string& path);

 private:
  Object obj_;
  std::optional<Value> leaf_;
  friend class JsonParser;
};

} // namespace ims::common
