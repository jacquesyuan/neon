#include "catch_amalgamated.hpp"

#include "memory/allocator.h"
#include "memory/linear_allocator.h"
#include "memory/pool_allocator.h"
#include "memory/stack_allocator.h"

TEST_CASE("system allocator honors alignment and balances accounting", "[memory]") {
    neon::memory::SystemAllocator allocator;
    const auto before = neon::memory::global_memory_stats().snapshot();

    void* pointer = allocator.allocate(13, 32);
    REQUIRE(pointer != nullptr);
    REQUIRE(reinterpret_cast<neon::usize>(pointer) % 32 == 0);
    REQUIRE(allocator.used_bytes() >= 13);
    REQUIRE(allocator.allocate(8, 3) == nullptr);

    allocator.deallocate(pointer);
    REQUIRE(allocator.used_bytes() == 0);
    const auto after = neon::memory::global_memory_stats().snapshot();
    REQUIRE(after.current_bytes == before.current_bytes);
    REQUIRE(after.live_allocations == before.live_allocations);

    void* zero = allocator.allocate(0);
    REQUIRE(zero != nullptr);
    allocator.deallocate(zero);
}

TEST_CASE("pool allocator rejects invalid requests and double frees", "[memory]") {
    neon::memory::PoolAllocator pool(24, 2);
    REQUIRE(pool.block_size() >= 24);

    void* first = pool.allocate(24);
    void* second = pool.allocate(1);
    REQUIRE(first != nullptr);
    REQUIRE(second != nullptr);
    REQUIRE(pool.allocate(1) == nullptr);
    REQUIRE(pool.allocate(25) == nullptr);
    REQUIRE(pool.allocate(1, 32) == nullptr);
    REQUIRE(pool.used_blocks() == 2);

    pool.deallocate(first);
    pool.deallocate(first); // ignored: block is already free
    REQUIRE(pool.used_blocks() == 1);
    void* replacement = pool.allocate(24);
    REQUIRE(replacement == first);
    REQUIRE(pool.used_blocks() == 2);

    pool.reset();
    REQUIRE(pool.used_blocks() == 0);
    REQUIRE(pool.free_blocks() == 2);
    REQUIRE(pool.allocate(24) != nullptr);
}

TEST_CASE("arena allocators honor markers, alignment, and capacity", "[memory]") {
    neon::memory::StackAllocator stack(128);
    const neon::usize marker = stack.mark();
    void* stacked = stack.allocate(13, 32);
    REQUIRE(stacked != nullptr);
    REQUIRE(reinterpret_cast<neon::usize>(stacked) % 32 == 0);
    REQUIRE(stack.used_bytes() > marker);
    REQUIRE(stack.allocate(1000) == nullptr);
    stack.pop(marker);
    REQUIRE(stack.used_bytes() == marker);

    neon::memory::LinearAllocator linear(64);
    void* linear_pointer = linear.allocate(7, 16);
    REQUIRE(linear_pointer != nullptr);
    REQUIRE(linear.used_bytes() >= 7);
    linear.reset();
    REQUIRE(linear.used_bytes() == 0);
    REQUIRE(linear.allocate(65) == nullptr);
}
