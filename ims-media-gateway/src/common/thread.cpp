#include "ims/common/thread.hpp"
#include "ims/common/log.hpp"

namespace ims::common {

ThreadPool::ThreadPool(size_t nthreads) : nthreads_(nthreads) {}
ThreadPool::~ThreadPool() { stop(); }

void ThreadPool::start() {
  std::lock_guard<std::mutex> lk(mu_);
  if (started_) return;
  started_ = true;
  stop_.reset();
  threads_.reserve(nthreads_);
  for (size_t i=0;i<nthreads_;++i) {
    threads_.emplace_back([this]{ worker_loop(); });
  }
  IMS_LOG_INFO("ThreadPool started with " + std::to_string(nthreads_) + " threads");
}

void ThreadPool::stop() {
  {
    std::lock_guard<std::mutex> lk(mu_);
    if (!started_) return;
    stop_.request_stop();
  }
  cv_.notify_all();
  for (auto& t : threads_) {
    if (t.joinable()) t.join();
  }
  threads_.clear();
  {
    std::lock_guard<std::mutex> lk(mu_);
    started_ = false;
    while(!q_.empty()) q_.pop();
  }
  IMS_LOG_INFO("ThreadPool stopped");
}

void ThreadPool::submit(std::function<void()> fn) {
  {
    std::lock_guard<std::mutex> lk(mu_);
    q_.push(std::move(fn));
  }
  cv_.notify_one();
}

void ThreadPool::worker_loop() {
  while(true) {
    std::function<void()> fn;
    {
      std::unique_lock<std::mutex> lk(mu_);
      cv_.wait(lk, [&]{ return stop_.stop_requested() || !q_.empty(); });
      if (stop_.stop_requested() && q_.empty()) return;
      fn = std::move(q_.front());
      q_.pop();
    }
    try { fn(); }
    catch (const std::exception& e) {
      IMS_LOG_ERROR(std::string("worker exception: ") + e.what());
    }
    catch (...) {
      IMS_LOG_ERROR("worker unknown exception");
    }
  }
}

} // namespace ims::common
