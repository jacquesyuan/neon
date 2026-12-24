// =============================================================================
// NEON Engine - dependency-aware task scheduler
// =============================================================================
#pragma once

#include "jobs/job_system.h"

#include <string>
#include <vector>

namespace neon {
namespace jobs {

using TaskId = u32;
constexpr TaskId INVALID_TASK = 0xFFFFFFFFu;

// Tasks form a directed acyclic graph. run_all executes each dependency-ready
// level concurrently on the supplied JobSystem. A task is never started before
// all of its dependencies have completed successfully.
class TaskScheduler {
public:
    TaskId add_task(std::string name, Job job,
                    std::vector<TaskId> dependencies = {});
    void clear();

    usize task_count() const { return tasks_.size(); }

    // Throws std::runtime_error for missing dependencies, cycles, empty jobs,
    // or a failed task. All jobs in a failed level are waited for before return.
    void run_all(JobSystem& jobs);

private:
    struct Task {
        std::string name;
        Job job;
        std::vector<TaskId> dependencies;
    };
    std::vector<Task> tasks_;
};

} // namespace jobs
} // namespace neon
