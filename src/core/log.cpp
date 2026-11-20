#include "core/log.h"

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <ctime>
#include <mutex>

namespace eng {
namespace {
std::mutex g_mutex;
std::FILE* g_file = nullptr;
LogLevel g_min = LogLevel::Trace;

void stamp(char* out, std::size_t n) {
    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto ms = duration_cast<milliseconds>(now.time_since_epoch()) % 1000;
    const std::time_t t = system_clock::to_time_t(now);
    std::tm tm{};
    localtime_r(&t, &tm);
    std::snprintf(out, n, "%02d:%02d:%02d.%03d", tm.tm_hour, tm.tm_min, tm.tm_sec,
                  static_cast<int>(ms.count()));
}
}  // namespace

const char* log_level_name(LogLevel lvl) {
    switch (lvl) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Info:  return "INFO";
        case LogLevel::Warn:  return "WARN";
        case LogLevel::Error: return "ERROR";
        case LogLevel::Fatal: return "FATAL";
    }
    return "?";
}

void log_open(const char* path) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file) { std::fclose(g_file); g_file = nullptr; }
    if (path) g_file = std::fopen(path, "w");
}

void log_close() {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (g_file) { std::fclose(g_file); g_file = nullptr; }
}

void log_set_min_level(LogLevel lvl) { g_min = lvl; }

void log_write(LogLevel lvl, const char* cat, const char* fmt, ...) {
    if (static_cast<int>(lvl) < static_cast<int>(g_min)) return;
    char ts[16];
    stamp(ts, sizeof ts);
    char msg[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(msg, sizeof msg, fmt, args);
    va_end(args);

    std::lock_guard<std::mutex> lock(g_mutex);
    const char* line_fmt = "%s %-5s [%s] %s\n";
    std::fprintf(stderr, line_fmt, ts, log_level_name(lvl), cat, msg);
    if (g_file) {
        std::fprintf(g_file, line_fmt, ts, log_level_name(lvl), cat, msg);
        std::fflush(g_file);
    }
}
}  // namespace eng
