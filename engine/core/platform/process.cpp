#include "core/platform/process.h"

#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <unistd.h>
#include <sys/resource.h>
#endif

namespace neon {
namespace process {

int pid() {
#ifdef _WIN32
    return static_cast<int>(GetCurrentProcessId());
#else
    return static_cast<int>(::getpid());
#endif
}

unsigned int hw_concurrency() {
#ifdef _WIN32
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    return si.dwNumberOfProcessors;
#else
    long n = ::sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? static_cast<unsigned int>(n) : 1u;
#endif
}

unsigned long long process_memory_usage_bytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
        return pmc.WorkingSetSize;
    return 0;
#else
    struct rusage ru{};
    if (::getrusage(RUSAGE_SELF, &ru) == 0) {
        return static_cast<unsigned long long>(ru.ru_maxrss) * 1024ULL;
    }
    return 0;
#endif
}

unsigned long long total_physical_memory_bytes() {
#ifdef _WIN32
    MEMORYSTATUSEX ms;
    ms.dwLength = sizeof(ms);
    if (GlobalMemoryStatusEx(&ms)) return ms.ullTotalPhys;
    return 0;
#else
    long pages = ::sysconf(_SC_PHYS_PAGES);
    long page_size = ::sysconf(_SC_PAGE_SIZE);
    if (pages > 0 && page_size > 0)
        return static_cast<unsigned long long>(pages) * static_cast<unsigned long long>(page_size);
    return 0;
#endif
}

double cpu_load() {
#ifdef _WIN32
    // Best-effort: not implemented on Windows without PDH; report 0.
    return 0.0;
#else
    double load = 0.0;
    if (::getloadavg(&load, 1) == 1) {
        unsigned int cores = hw_concurrency();
        return cores ? load / static_cast<double>(cores) : 0.0;
    }
    return 0.0;
#endif
}

bool has_env(const std::string& name) { return std::getenv(name.c_str()) != nullptr; }

std::string get_env(const std::string& name, const std::string& fallback) {
    const char* v = std::getenv(name.c_str());
    return v ? std::string(v) : fallback;
}

} // namespace process
} // namespace neon
