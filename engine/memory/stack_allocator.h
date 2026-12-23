// =============================================================================
// NEON Engine - stack (arena) allocator with marker/pop semantics
// =============================================================================
#pragma once

#include "memory/allocator.h"

namespace neon {
namespace memory {

class StackAllocator : public Allocator {
public:
    StackAllocator(usize capacity, const char* name = "stack");
    ~StackAllocator() override;

    void* allocate(usize size, usize align = 16) override;
    void deallocate(void* p, usize size = 0) override; // use pop()/reset()
    void reset() override { offset_ = 0; }

    usize mark() const { return offset_; }
    void pop(usize marker) { if (marker <= offset_) offset_ = marker; }

    usize used_bytes() const override { return offset_; }
    usize capacity_bytes() const override { return capacity_; }
    const char* name() const override { return name_; }
    usize peak_bytes() const { return peak_; }

private:
    usize capacity_;
    usize backing_size_ = 0;
    u8* buffer_ = nullptr;
    usize offset_ = 0;
    usize peak_ = 0;
    const char* name_;
};

} // namespace memory
} // namespace neon
