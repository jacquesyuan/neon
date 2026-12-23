#include "jobs/job_system.h"

#include "core/platform/process.h"

#include <algorithm>
#include <stdexcept>

namespace neon {
namespace jobs {

JobSystem::JobSystem(usize worker_count)
    : worker_count_(worker_count == 0
                        ? static_cast<usize>(std::max(1u, process::hw_concurrency()))
                        : worker_count) {
    workers_.reserve(worker_count_);
    for (usize i = 0; i < worker_count_; ++i)
        workers_.emplace_back([this] { worker_loop(); });
}

JobSystem::~JobSystem() {
    shutdown();
}

std::future<void> JobSystem::submit(Job job) {
    if (!job) throw std::invalid_argument("cannot submit an empty job");

    auto task = std::make_shared<std::packaged_task<void()>>(std::move(job));
    auto future = task->get_future();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_) throw std::runtime_error("job system is shutting down");
        queue_.push([task] { (*task)(); });
    }
    condition_.notify_one();
    return future;
}

bool JobSystem::is_worker_thread() const {
    const auto current = std::this_thread::get_id();
    for (const auto& worker : workers_) {
        if (worker.get_id() == current) return true;
    }
    return false;
}

void JobSystem::worker_loop() {
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            condition_.wait(lock, [this] { return stopping_ || !queue_.empty(); });
            if (queue_.empty()) {
                if (stopping_) return;
                continue;
            }
            job = std::move(queue_.front());
            queue_.pop();
        }
        job();
    }
}

void JobSystem::shutdown() {
    if (is_worker_thread())
        throw std::logic_error("job system cannot be shut down from a worker thread");

    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_ && workers_.empty()) return;
        stopping_ = true;
    }
    condition_.notify_all();
    for (auto& worker : workers_) {
        if (worker.joinable()) worker.join();
    }
    workers_.clear();
}

} // namespace jobs
} // namespace neon
