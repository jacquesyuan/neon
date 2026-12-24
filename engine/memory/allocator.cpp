#include "memory/allocator.h"
#include "memory/aligned.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <limits>

namespace neon {
namespace memory {
namespace {

bool is_power_of_two(usize value) {
    return value != 0 && (value & (value - 1)) == 0;
}

bool align_up(usize value, usize alignment, usize& result) {
    if (!is_power_of_two(alignment) || value > std::numeric_limits<usize>::max() - (alignment - 1))
        return false;
    result = (value + alignment - 1) & ~(alignment - 1);
    return true;
}

} // namespace

void MemoryStats::record_alloc(usize bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    total_allocated += bytes;
    current_bytes += static_cast<i64>(bytes);
    if (current_bytes > peak_bytes) peak_bytes = current_bytes;
    ++allocation_count;
    ++live_allocations;
}

void MemoryStats::record_free(usize bytes) {
    std::lock_guard<std::mutex> lock(mutex_);
    total_deallocated += bytes;
    if (bytes > static_cast<u64>(current_bytes > 0 ? current_bytes : 0))
        current_bytes = 0;
    else
        current_bytes -= static_cast<i64>(bytes);
    if (live_allocations > 0) --live_allocations;
}

MemoryStatsSnapshot MemoryStats::snapshot() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return MemoryStatsSnapshot{total_allocated, total_deallocated, current_bytes,
                               peak_bytes, allocation_count, live_allocations};
}

MemoryStats& global_memory_stats() {
    static MemoryStats stats;
    return stats;
}

SystemAllocator::~SystemAllocator() {
    reset();
}

void* SystemAllocator::allocate(usize size, usize align) {
    if (size == 0) size = 1;
    if (!is_power_of_two(align)) return nullptr;
    const usize alignment = std::max(align, alignof(std::max_align_t));
    usize allocation_size = 0;
    if (!align_up(size, alignment, allocation_size)) return nullptr;

    void* pointer = aligned_allocate(alignment, allocation_size);
    if (!pointer) return nullptr;
    std::memset(pointer, 0, allocation_size);
    {
        std::lock_guard<std::mutex> lock(mutex_);
        allocations_[pointer] = allocation_size;
        used_ += allocation_size;
    }
    global_memory_stats().record_alloc(allocation_size);
    return pointer;
}

void SystemAllocator::deallocate(void* pointer, usize /*size*/) {
    if (!pointer) return;
    usize allocation_size = 0;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        const auto it = allocations_.find(pointer);
        if (it == allocations_.end()) return; // not owned by this allocator
        allocation_size = it->second;
        allocations_.erase(it);
        used_ -= allocation_size;
    }
    global_memory_stats().record_free(allocation_size);
    aligned_deallocate(pointer);
}

void SystemAllocator::reset() {
    std::lock_guard<std::mutex> lock(mutex_);
    for (const auto& item : allocations_) {
        global_memory_stats().record_free(item.second);
        aligned_deallocate(item.first);
    }
    allocations_.clear();
    used_ = 0;
}

usize SystemAllocator::used_bytes() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return used_;
}

usize SystemAllocator::capacity_bytes() const {
    return used_bytes();
}

} // namespace memory
} // namespace neon
