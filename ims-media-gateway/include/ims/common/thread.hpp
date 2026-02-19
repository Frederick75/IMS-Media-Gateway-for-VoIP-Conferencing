#pragma once
#include <atomic>
#include <functional>
#include <thread>
#include <vector>
#include <condition_variable>
#include <mutex>
#include <queue>

namespace ims::common {

class StopToken {
 public:
  void request_stop() { stop_.store(true, std::memory_order_relaxed); }
  void reset() { stop_.store(false, std::memory_order_relaxed); }
  bool stop_requested() const { return stop_.load(std::memory_order_relaxed); }
 private:
  std::atomic<bool> stop_{false};
};

class ThreadPool {
 public:
  explicit ThreadPool(size_t nthreads);
  ~ThreadPool();

  void start();
  void stop();

  void submit(std::function<void()> fn);

 private:
  void worker_loop();

  size_t nthreads_{0};
  std::vector<std::thread> threads_;
  std::mutex mu_;
  std::condition_variable cv_;
  std::queue<std::function<void()>> q_;
  StopToken stop_;
  bool started_{false};
};

} // namespace ims::common
