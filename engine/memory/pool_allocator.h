// =============================================================================
// NEON Engine - fixed-block pool allocator
// =============================================================================
#pragma once

#include "memory/allocator.h"

#include <cstddef>
#include <vector>

namespace neon {
namespace memory {

// Fixed-size blocks from one aligned backing buffer. The pool uses 16-byte
// block alignment; requests needing a different size or stronger alignment are
// rejected rather than silently returning a misaligned pointer.
class PoolAllocator : public Allocator {
public:
    PoolAllocator(usize block_size, usize block_count, const char* name = "pool");
    ~PoolAllocator() override;

    void* allocate(usize size, usize align = 16) override;
    void deallocate(void* p, usize size = 0) override;
    void reset() override;
    usize used_bytes() const override { return used_blocks_ * block_size_; }
    usize capacity_bytes() const override { return backing_size_; }
    const char* name() const override { return name_; }

    usize block_size() const { return block_size_; }
    usize block_count() const { return block_count_; }
    usize used_blocks() const { return used_blocks_; }
    usize free_blocks() const { return block_count_ - used_blocks_; }

private:
    usize block_size_;
    usize block_count_;
    usize backing_size_ = 0;
    u8* buffer_ = nullptr;
    void* free_list_ = nullptr;
    const char* name_;
    usize used_blocks_ = 0;
    std::vector<u8> allocated_;
};

} // namespace memory
} // namespace neon
