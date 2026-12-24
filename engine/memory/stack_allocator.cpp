#include "memory/stack_allocator.h"
#include "memory/aligned.h"

#include <cstdlib>
#include <limits>
#include <new>

namespace neon {
namespace memory {
namespace {

bool power_of_two(usize value) {
    return value != 0 && (value & (value - 1)) == 0;
}

} // namespace

StackAllocator::StackAllocator(usize capacity, const char* name)
    : capacity_(capacity), name_(name) {
    if (capacity_ == 0) return;
    if (capacity_ > std::numeric_limits<usize>::max() - 15) throw std::bad_alloc();
    backing_size_ = (capacity_ + 15) & ~usize{15};
    buffer_ = static_cast<u8*>(aligned_allocate(16, backing_size_));
    if (!buffer_) throw std::bad_alloc();
    global_memory_stats().record_alloc(backing_size_);
}

StackAllocator::~StackAllocator() {
    if (buffer_) {
        global_memory_stats().record_free(backing_size_);
        aligned_deallocate(buffer_);
    }
}

void* StackAllocator::allocate(usize size, usize align) {
    if (!buffer_ || size == 0 || !power_of_two(align)) return nullptr;
    const usize base = reinterpret_cast<usize>(buffer_);
    const usize current = base + offset_;
    if (current > std::numeric_limits<usize>::max() - (align - 1)) return nullptr;
    const usize aligned = (current + align - 1) & ~(align - 1);
    const usize new_offset = aligned - base;
    if (new_offset > capacity_ || size > capacity_ - new_offset) return nullptr;

    offset_ = new_offset + size;
    if (offset_ > peak_) peak_ = offset_;
    return buffer_ + new_offset;
}

void StackAllocator::deallocate(void* /*p*/, usize /*size*/) {
    // Stack allocations are reclaimed by pop() or reset().
}

} // namespace memory
} // namespace neon
