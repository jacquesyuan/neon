// =============================================================================
// NEON Engine - assertions and static checks
// =============================================================================
#pragma once

#include <cstdio>
#include <cstdlib>

namespace neon {

// NEON_ASSERT always compiles in; NEON_DEBUG_ASSERT is stripped in Release.
#ifdef NDEBUG
#define NEON_DEBUG_ASSERT(cond, msg) ((void)0)
#else
#define NEON_DEBUG_ASSERT(cond, msg)                                                \
    do {                                                                            \
        if (!(cond)) {                                                              \
            ::neon::detail::assert_fail(__FILE__, __LINE__, __func__, #cond, msg);  \
        }                                                                           \
    } while (0)
#endif

#define NEON_ASSERT(cond, msg)                                                     \
    do {                                                                            \
        if (!(cond)) {                                                              \
            ::neon::detail::assert_fail(__FILE__, __LINE__, __func__, #cond, msg);  \
        }                                                                           \
    } while (0)

namespace detail {
[[noreturn]] inline void assert_fail(const char* file, int line, const char* func,
                                     const char* cond, const char* msg) {
    std::fprintf(stderr, "[NEON ASSERT] %s:%d in %s\n  condition: %s\n  message  : %s\n",
                 file, line, func, cond, msg ? msg : "(none)");
    std::fflush(stderr);
    std::abort();
}
} // namespace detail

} // namespace neon
