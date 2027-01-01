#pragma once
// =====================================================================================
// core/util/main_queue.hpp
// Developer: Snagar.Dev
//
// Role:
//   Jobs for the main thread. X-Plane's functions may only be called from the main
//   thread; a worker thread (download, file scan, random mission) posts a job here and
//   gets a std::future for the result. The plugin's flight loop runs the jobs.
//
// Flow:
//   worker: auto f = queue.post_cai([]{ return XPLMFindDataRef(...) != nullptr; });
//           if (f.wait_for(2s) == std::future_status::ready) ... f.get()
//   main:   flight loop -> queue.run_pending_cai(budget) -> each job runs, its future is set
//   A job that throws gives the exception to its future (get() throws it again).
//   At shutdown: cancel_all_cai() - waiting futures get a "cancelled" exception.
//
// Functions:
//   post_cai()        - adds a job (any thread); returns std::future<result>.
//   run_pending_cai() - runs jobs (main thread) until the queue is empty or the time
//                       budget is used; returns how many ran.
//   pending_cai()     - how many jobs wait.
//   cancel_all_cai()  - drops every waiting job.
// =====================================================================================

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <type_traits>

namespace mx::util
{

// main_queue_cai
// Role: jobs for the main thread (see the file comment).
class main_queue_cai
{
public:
  template <class Fn>
  auto post_cai(Fn&& lmbda_job) -> std::future<std::invoke_result_t<Fn>>
  {
    using result_type = std::invoke_result_t<Fn>;
    auto task         = std::make_shared<std::packaged_task<result_type()>>(std::forward<Fn>(lmbda_job));
    auto future       = task->get_future();
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      // a job dropped without running sets "broken promise" on its future
      m_jobs.push_back([task] { (*task)(); });
    }
    m_posted.fetch_add(1);   // 112: the logic loop wakes up faster for a while
    return future;
  }

  // Runs jobs until none are left or "budget" is used (at least one job runs).
  int run_pending_cai(std::chrono::microseconds budget = std::chrono::microseconds(2000))
  {
    const auto start = std::chrono::steady_clock::now();
    int        count = 0;
    while (true)
    {
      job next;
      {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_jobs.empty())
          break;
        next = std::move(m_jobs.front());
        m_jobs.pop_front();
      }
      next();   // packaged_task keeps exceptions for the future
      ++count;
      if (std::chrono::steady_clock::now() - start >= budget)
        break;
    }
    return count;
  }

  // 112: how many jobs were ever posted (the loop sees a worker at work)
  std::uint64_t posted_cai() const { return m_posted.load(); }

  std::size_t pending_cai() const
  {
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_jobs.size();
  }

  // Drops every waiting job; their futures report std::future_errc::broken_promise.
  void cancel_all_cai()
  {
    std::deque<job> dropped;
    {
      std::lock_guard<std::mutex> lock(m_mutex);
      dropped.swap(m_jobs);
    }
    // destroyed here, outside the lock
  }

private:
  using job = std::function<void()>;

  mutable std::mutex         m_mutex;
  std::deque<job>            m_jobs;
  std::atomic<std::uint64_t> m_posted{ 0 };
};

} // namespace mx::util
