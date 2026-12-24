#include "core/log.h"

#include <chrono>
#include <cstdio>
#include <ctime>

namespace neon {
namespace {

std::string timestamp() {
    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto time = system_clock::to_time_t(now);
    const auto micros = duration_cast<microseconds>(now.time_since_epoch()) % 1'000'000;
    std::tm broken_down{};
#ifdef _WIN32
    localtime_s(&broken_down, &time);
#else
    localtime_r(&time, &broken_down);
#endif
    char date[32] = {};
    std::strftime(date, sizeof(date), "%H:%M:%S", &broken_down);
    char result[48] = {};
    std::snprintf(result, sizeof(result), "%s.%06lld", date,
                  static_cast<long long>(micros.count()));
    return result;
}

std::string escape_json(const std::string& value) {
    static const char* hex = "0123456789ABCDEF";
    std::string result;
    result.reserve(value.size() + 8);
    for (const unsigned char c : value) {
        switch (c) {
            case '"': result += "\\\""; break;
            case '\\': result += "\\\\"; break;
            case '\b': result += "\\b"; break;
            case '\f': result += "\\f"; break;
            case '\n': result += "\\n"; break;
            case '\r': result += "\\r"; break;
            case '\t': result += "\\t"; break;
            default:
                if (c < 0x20) {
                    result += "\\u00";
                    result += hex[(c >> 4) & 0xF];
                    result += hex[c & 0xF];
                } else {
                    result += static_cast<char>(c);
                }
        }
    }
    return result;
}

} // namespace

const char* to_string(LogLevel level) {
    switch (level) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info: return "INFO ";
        case LogLevel::Warn: return "WARN ";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Fatal: return "FATAL";
        case LogLevel::None: return "NONE ";
    }
    return "UNKNOWN";
}

Logger& Logger::instance() {
    static Logger logger;
    return logger;
}

Logger::Logger() {
    sinks_.push_back(Sink{nullptr, false, false});
}

Logger::~Logger() {
    clear_file_sinks();
}

void Logger::set_level(LogLevel level) {
    std::scoped_lock lock(mutex_);
    min_level_ = level;
}

LogLevel Logger::level() const {
    std::scoped_lock lock(mutex_);
    return min_level_;
}

bool Logger::add_file_sink(const std::string& path, bool json) {
    FILE* file = std::fopen(path.c_str(), "a");
    if (!file) return false;
    std::scoped_lock lock(mutex_);
    sinks_.push_back(Sink{file, json, true});
    return true;
}

void Logger::clear_file_sinks() {
    std::scoped_lock lock(mutex_);
    for (auto& sink : sinks_) {
        if (sink.owns && sink.fp) std::fclose(sink.fp);
    }
    sinks_.clear();
    sinks_.push_back(Sink{nullptr, false, false});
}

void Logger::flush() {
    std::scoped_lock lock(mutex_);
    for (auto& sink : sinks_) {
        if (sink.fp) std::fflush(sink.fp);
    }
    std::fflush(stdout);
}

void Logger::log_impl(LogLevel level, const char* file, int line,
                      const std::string& message) {
    std::scoped_lock lock(mutex_);
    if (level < min_level_) return;
    const std::string time = timestamp();
    const std::string json_line =
        "{\"ts\":\"" + escape_json(time) + "\",\"level\":\"" +
        escape_json(to_string(level)) + "\",\"msg\":\"" + escape_json(message) +
        "\",\"file\":\"" + escape_json(file ? file : "") + "\",\"line\":" +
        std::to_string(line) + "}";

    for (auto& sink : sinks_) {
        if (sink.json) {
            if (sink.fp) std::fprintf(sink.fp, "%s\n", json_line.c_str());
        } else if (sink.fp) {
            std::fprintf(sink.fp, "[%s] %s:%d %s\n", to_string(level),
                         file ? file : "", line, message.c_str());
        } else {
            std::fprintf(stdout, "[%s] %s\n", to_string(level), message.c_str());
        }
    }
}

void Logger::log_json(LogLevel level, const std::string& message,
                      const std::vector<std::pair<std::string, std::string>>& values) {
    std::scoped_lock lock(mutex_);
    if (level < min_level_) return;
    std::string line = "{\"ts\":\"" + escape_json(timestamp()) +
                       "\",\"level\":\"" + escape_json(to_string(level)) +
                       "\",\"msg\":\"" + escape_json(message) + "\"";
    for (const auto& item : values)
        line += ",\"" + escape_json(item.first) + "\":\"" + escape_json(item.second) + "\"";
    line += "}";

    for (auto& sink : sinks_) {
        if (sink.json) {
            if (sink.fp) std::fprintf(sink.fp, "%s\n", line.c_str());
        } else if (sink.fp) {
            std::fprintf(sink.fp, "[%s] %s\n", to_string(level), message.c_str());
        } else {
            std::fprintf(stdout, "[%s] %s\n", to_string(level), message.c_str());
        }
    }
}

} // namespace neon
