// =============================================================================
// NEON Engine - multithreaded job system
// =============================================================================
#pragma once

#include "core/types.h"

#include <condition_variable>
#include <functional>
#include <future>
#include <mutex>
#include <queue>
#include <thread>
#include <vector>

namespace neon {
namespace jobs {

using Job = std::function<void()>;

// A fixed-size worker pool. Submitted jobs are executed exactly once unless the
// pool is destroyed while jobs are outstanding. shutdown() drains queued jobs.
class JobSystem {
public:
    // worker_count == 0 selects the detected hardware concurrency (minimum 1).
    explicit JobSystem(usize worker_count = 0);
    ~JobSystem();

    JobSystem(const JobSystem&) = delete;
    JobSystem& operator=(const JobSystem&) = delete;

    std::future<void> submit(Job job);

    // Execute fn(index) for [0, count). Calls from a worker thread execute
    // inline to avoid starving the pool; external callers get parallel batches.
    template <typename F>
    void parallel_for(usize count, F&& fn) {
        if (count == 0) return;
        if (worker_count_ == 1 || is_worker_thread()) {
            for (usize i = 0; i < count; ++i) fn(i);
            return;
        }

        const usize batch_count = count < worker_count_ * 2 ? count : worker_count_ * 2;
        std::vector<std::future<void>> futures;
        futures.reserve(batch_count);
        try {
            for (usize batch = 0; batch < batch_count; ++batch) {
                const usize begin = count * batch / batch_count;
                const usize end = count * (batch + 1) / batch_count;
                futures.push_back(submit([begin, end, &fn]() {
                    for (usize i = begin; i < end; ++i) fn(i);
                }));
            }
        } catch (...) {
            for (auto& future : futures) {
                if (future.valid()) {
                    try { future.wait(); } catch (...) {}
                }
            }
            throw;
        }

        std::exception_ptr first_error;
        for (auto& future : futures) {
            try { future.get(); }
            catch (...) { if (!first_error) first_error = std::current_exception(); }
        }
        if (first_error) std::rethrow_exception(first_error);
    }

    usize worker_count() const { return worker_count_; }
    bool is_worker_thread() const;

    // Stop accepting work, drain queued jobs, and join all workers. Must be
    // called from a non-worker thread.
    void shutdown();

private:
    void worker_loop();

    const usize worker_count_;
    std::vector<std::thread> workers_;
    std::queue<Job> queue_;
    std::mutex mutex_;
    std::condition_variable condition_;
    bool stopping_ = false;
};

} // namespace jobs
} // namespace neon
