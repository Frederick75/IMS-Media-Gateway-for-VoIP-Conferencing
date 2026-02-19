#include "ims/common/config.hpp"
#include "ims/common/log.hpp"
#include <fstream>
#include <sstream>
#include <optional>
#include <cctype>
#include <cstring>

namespace ims::common {

bool Config::has(const std::string& key) const { return obj_.find(key) != obj_.end(); }

const Config& Config::at(const std::string& key) const {
  static Config empty;
  auto it = obj_.find(key);
  return it == obj_.end() ? empty : it->second;
}

const Config::Value& Config::leaf() const {
  static Value nullv{nullptr};
  return leaf_.has_value() ? *leaf_ : nullv;
}

std::string Config::get_string(const std::string& key, const std::string& def) const {
  const auto& c = at(key);
  if (!c.leaf_.has_value()) return def;
  if (auto p = std::get_if<std::string>(&*c.leaf_)) return *p;
  return def;
}

int64_t Config::get_i64(const std::string& key, int64_t def) const {
  const auto& c = at(key);
  if (!c.leaf_.has_value()) return def;
  if (auto p = std::get_if<int64_t>(&*c.leaf_)) return *p;
  if (auto d = std::get_if<double>(&*c.leaf_)) return static_cast<int64_t>(*d);
  return def;
}

double Config::get_f64(const std::string& key, double def) const {
  const auto& c = at(key);
  if (!c.leaf_.has_value()) return def;
  if (auto p = std::get_if<double>(&*c.leaf_)) return *p;
  if (auto i = std::get_if<int64_t>(&*c.leaf_)) return static_cast<double>(*i);
  return def;
}

bool Config::get_bool(const std::string& key, bool def) const {
  const auto& c = at(key);
  if (!c.leaf_.has_value()) return def;
  if (auto p = std::get_if<bool>(&*c.leaf_)) return *p;
  return def;
}

// --- Minimal JSON Parser (object-only, no arrays) ---
class JsonParser {
 public:
  explicit JsonParser(std::string s) : s_(std::move(s)) {}
  Result<Config> parse() {
    skip_ws();
    auto v = parse_value();
    skip_ws();
    if (!v) return Result<Config>::Error(v.status.message);
    return v;
  }

 private:
  Result<Config> parse_value() {
    skip_ws();
    if (peek() == '{') return parse_object();
    if (peek() == '"') return parse_string_leaf();
    if (std::isdigit(peek()) || peek()=='-' ) return parse_number_leaf();
    if (match("true")) return Result<Config>::Ok(make_leaf(true));
    if (match("false")) return Result<Config>::Ok(make_leaf(false));
    if (match("null")) return Result<Config>::Ok(make_leaf(nullptr));
    return Result<Config>::Error("invalid json value near pos " + std::to_string(i_));
  }

  Result<Config> parse_object() {
    if (get() != '{') return Result<Config>::Error("expected {");
    Config::Object obj;
    skip_ws();
    if (peek() == '}') { get(); return Result<Config>::Ok(Config{std::move(obj)}); }
    while (true) {
      skip_ws();
      auto k = parse_string();
      if (!k) return Result<Config>::Error(k.status.message);
      skip_ws();
      if (get() != ':') return Result<Config>::Error("expected :");
      auto v = parse_value();
      if (!v) return Result<Config>::Error(v.status.message);
      obj.emplace(std::move(k.value), std::move(v.value));
      skip_ws();
      char c = get();
      if (c == '}') break;
      if (c != ',') return Result<Config>::Error("expected , or }");
    }
    return Result<Config>::Ok(Config{std::move(obj)});
  }

  Result<std::string> parse_string() {
    if (get() != '"') return Result<std::string>::Error("expected string");
    std::string out;
    while (i_ < s_.size()) {
      char c = get();
      if (c == '"') break;
      if (c == '\\') {
        char e = get();
        switch(e) {
          case '"': out.push_back('"'); break;
          case '\\': out.push_back('\\'); break;
          case '/': out.push_back('/'); break;
          case 'b': out.push_back('\b'); break;
          case 'f': out.push_back('\f'); break;
          case 'n': out.push_back('\n'); break;
          case 'r': out.push_back('\r'); break;
          case 't': out.push_back('\t'); break;
          default: return Result<std::string>::Error("unsupported escape");
        }
      } else {
        out.push_back(c);
      }
    }
    return Result<std::string>::Ok(std::move(out));
  }

  Result<Config> parse_string_leaf() {
    auto s = parse_string();
    if (!s) return Result<Config>::Error(s.status.message);
    return Result<Config>::Ok(make_leaf(std::move(s.value)));
  }

  Result<Config> parse_number_leaf() {
    size_t start = i_;
    if (peek()=='-') get();
    while (std::isdigit(peek())) get();
    bool is_double=false;
    if (peek()=='.') { is_double=true; get(); while (std::isdigit(peek())) get(); }
    std::string num = s_.substr(start, i_-start);
    try {
      if (is_double) return Result<Config>::Ok(make_leaf(std::stod(num)));
      return Result<Config>::Ok(make_leaf(static_cast<int64_t>(std::stoll(num))));
    } catch (...) {
      return Result<Config>::Error("bad number: " + num);
    }
  }

  static Config make_leaf(std::nullptr_t) { Config c; c.leaf_=Config::Value{nullptr}; return c; }
  static Config make_leaf(bool b) { Config c; c.leaf_=Config::Value{b}; return c; }
  static Config make_leaf(int64_t v) { Config c; c.leaf_=Config::Value{v}; return c; }
  static Config make_leaf(double v) { Config c; c.leaf_=Config::Value{v}; return c; }
  static Config make_leaf(std::string v) { Config c; c.leaf_=Config::Value{std::move(v)}; return c; }

  void skip_ws() { while(i_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[i_]))) ++i_; }
  char peek() const { return i_ < s_.size() ? s_[i_] : '\0'; }
  char get() { return i_ < s_.size() ? s_[i_++] : '\0'; }

  bool match(const char* lit) {
    size_t n = std::strlen(lit);
    if (s_.substr(i_, n) == lit) { i_ += n; return true; }
    return false;
  }

  std::string s_;
  size_t i_{0};
};

Result<Config> Config::load_json_file(const std::string& path) {
  std::ifstream in(path);
  if (!in) return Result<Config>::Error("cannot open config: " + path);
  std::stringstream ss; ss << in.rdbuf();
  JsonParser p(ss.str());
  auto r = p.parse();
  if (!r) IMS_LOG_ERROR("Config parse error: " + r.status.message);
  return r;
}

} // namespace ims::common
