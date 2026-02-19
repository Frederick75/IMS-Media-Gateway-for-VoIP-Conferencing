#pragma once
#include <string>
#include <utility>

namespace ims::common {

struct Status {
  bool ok{true};
  std::string message;

  static Status Ok() { return {true, {}}; }
  static Status Error(std::string msg) { return {false, std::move(msg)}; }
};

template <typename T>
struct Result {
  Status status;
  T value;

  static Result Ok(T v) { return {Status::Ok(), std::move(v)}; }
  static Result Error(std::string msg) { return {Status::Error(std::move(msg)), T{}}; }
  explicit operator bool() const { return status.ok; }
};

} // namespace ims::common
