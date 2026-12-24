// =============================================================================
// NEON Engine - logging subsystem
// =============================================================================
#pragma once

#include <cstdio>
#include <mutex>
#include <string>
#include <utility>
#include <vector>

namespace neon {

enum class LogLevel : int {
    Trace = 0,
    Debug = 1,
    Info = 2,
    Warn = 3,
    Error = 4,
    Fatal = 5,
    None = 6
};

const char* to_string(LogLevel level);

class Logger {
public:
    static Logger& instance();

    void set_level(LogLevel level);
    LogLevel level() const;

    bool add_file_sink(const std::string& path, bool json = false);
    void clear_file_sinks();

    template <typename... Args>
    void log(LogLevel level, const char* file, int line, const std::string& message) {
        log_impl(level, file, line, message);
    }

    void log_json(LogLevel level, const std::string& message,
                  const std::vector<std::pair<std::string, std::string>>& values);
    void flush();

private:
    Logger();
    ~Logger();

    void log_impl(LogLevel level, const char* file, int line, const std::string& message);

    struct Sink {
        FILE* fp = nullptr;
        bool json = false;
        bool owns = false;
    };

    mutable std::mutex mutex_;
    LogLevel min_level_ = LogLevel::Info;
    std::vector<Sink> sinks_;
};

} // namespace neon

#define NEON_LOG(level, msg) \
    ::neon::Logger::instance().log((level), __FILE__, __LINE__, (msg))
#define NEON_TRACE(msg) NEON_LOG(::neon::LogLevel::Trace, msg)
#define NEON_DEBUG(msg) NEON_LOG(::neon::LogLevel::Debug, msg)
#define NEON_INFO(msg)  NEON_LOG(::neon::LogLevel::Info, msg)
#define NEON_WARN(msg)  NEON_LOG(::neon::LogLevel::Warn, msg)
#define NEON_ERROR(msg) NEON_LOG(::neon::LogLevel::Error, msg)
#define NEON_FATAL(msg) NEON_LOG(::neon::LogLevel::Fatal, msg)
