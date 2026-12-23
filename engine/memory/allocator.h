// =============================================================================
// NEON Engine - allocator interfaces and global memory accounting
// =============================================================================
#pragma once

#include "core/types.h"

#include <cstddef>
#include <mutex>
#include <string>
#include <unordered_map>

namespace neon {
namespace memory {

// All allocators implement this interface. Alignment is honored when the
// allocator can satisfy the request; allocation failure returns nullptr.
class Allocator {
public:
    virtual ~Allocator() = default;
    virtual void* allocate(usize size, usize align = 16) = 0;
    // size is optional for arena/pool allocators. SystemAllocator uses its
    // internal allocation record when size is zero.
    virtual void deallocate(void* p, usize size = 0) = 0;
    virtual void reset() = 0;
    virtual usize used_bytes() const = 0;
    virtual usize capacity_bytes() const = 0;
    virtual const char* name() const = 0;
};

struct MemoryStatsSnapshot {
    u64 total_allocated = 0;
    u64 total_deallocated = 0;
    i64 current_bytes = 0;
    i64 peak_bytes = 0;
    u64 allocation_count = 0;
    u64 live_allocations = 0;
};

// Thread-safe counters used by telemetry. Allocators report backing-store
// allocations here; individual arena allocations are reported by used_bytes().
struct MemoryStats {
    u64 total_allocated = 0;
    u64 total_deallocated = 0;
    i64 current_bytes = 0;
    i64 peak_bytes = 0;
    u64 allocation_count = 0;
    u64 live_allocations = 0;

    void record_alloc(usize bytes);
    void record_free(usize bytes);
    MemoryStatsSnapshot snapshot() const;

private:
    mutable std::mutex mutex_;
};

MemoryStats& global_memory_stats();

class SystemAllocator : public Allocator {
public:
    explicit SystemAllocator(const char* n = "system") : name_(n ? n : "system") {}
    ~SystemAllocator() override;

    void* allocate(usize size, usize align = 16) override;
    void deallocate(void* p, usize size = 0) override;
    void reset() override;
    usize used_bytes() const override;
    usize capacity_bytes() const override;
    const char* name() const override { return name_.c_str(); }

private:
    std::string name_;
    mutable std::mutex mutex_;
    std::unordered_map<void*, usize> allocations_;
    usize used_ = 0;
};

} // namespace memory
} // namespace neon
