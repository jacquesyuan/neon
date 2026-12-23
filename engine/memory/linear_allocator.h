// =============================================================================
// NEON Engine - linear (bump) allocator
// =============================================================================
#pragma once

#include "memory/allocator.h"

namespace neon {
namespace memory {

class LinearAllocator : public Allocator {
public:
    LinearAllocator(usize capacity, const char* name = "linear");
    ~LinearAllocator() override;

    void* allocate(usize size, usize align = 16) override;
    void deallocate(void* p, usize size = 0) override; // use reset()
    void reset() override { offset_ = 0; }

    usize used_bytes() const override { return offset_; }
    usize capacity_bytes() const override { return capacity_; }
    const char* name() const override { return name_; }

private:
    usize capacity_;
    usize backing_size_ = 0;
    u8* buffer_ = nullptr;
    usize offset_ = 0;
    const char* name_;
};

} // namespace memory
} // namespace neon
