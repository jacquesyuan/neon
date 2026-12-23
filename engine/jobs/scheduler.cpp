#include "jobs/scheduler.h"

#include <stdexcept>
#include <unordered_set>

namespace neon {
namespace jobs {

TaskId TaskScheduler::add_task(std::string name, Job job,
                               std::vector<TaskId> dependencies) {
    if (name.empty()) throw std::invalid_argument("task name cannot be empty");
    if (!job) throw std::invalid_argument("task job cannot be empty");
    tasks_.push_back(Task{std::move(name), std::move(job), std::move(dependencies)});
    return static_cast<TaskId>(tasks_.size() - 1);
}

void TaskScheduler::clear() {
    tasks_.clear();
}

void TaskScheduler::run_all(JobSystem& job_system) {
    const usize count = tasks_.size();
    if (count == 0) return;

    std::vector<bool> completed(count, false);
    usize completed_count = 0;

    while (completed_count < count) {
        std::vector<TaskId> ready;
        for (TaskId id = 0; id < count; ++id) {
            if (completed[id]) continue;
            bool dependencies_done = true;
            for (TaskId dependency : tasks_[id].dependencies) {
                if (dependency >= count || !completed[dependency]) {
                    dependencies_done = false;
                    break;
                }
            }
            if (dependencies_done) ready.push_back(id);
        }

        if (ready.empty()) {
            // Distinguish a missing dependency from a cycle in the error text.
            for (const auto& task : tasks_) {
                for (TaskId dependency : task.dependencies) {
                    if (dependency >= count)
                        throw std::runtime_error("task references a missing dependency");
                }
            }
            throw std::runtime_error("task graph contains a dependency cycle");
        }

        std::vector<std::future<void>> futures;
        futures.reserve(ready.size());
        for (TaskId id : ready) futures.push_back(job_system.submit(tasks_[id].job));

        std::exception_ptr first_error;
        for (auto& future : futures) {
            try { future.get(); }
            catch (...) { if (!first_error) first_error = std::current_exception(); }
        }
        if (first_error) std::rethrow_exception(first_error);

        for (TaskId id : ready) {
            completed[id] = true;
            ++completed_count;
        }
    }
}

} // namespace jobs
} // namespace neon
