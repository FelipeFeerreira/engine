#pragma once
// Log mínimo: categoria, timestamp e nível. Escreve em stderr e, se aberto, em arquivo.
namespace eng {

enum class LogLevel : int { Trace = 0, Info, Warn, Error, Fatal };

const char* log_level_name(LogLevel lvl);

// path == nullptr: só stderr.
void log_open(const char* path);
void log_close();
void log_set_min_level(LogLevel lvl);
void log_write(LogLevel lvl, const char* cat, const char* fmt, ...)
    __attribute__((format(printf, 3, 4)));

}  // namespace eng

#define ENG_TRACE(cat, ...) ::eng::log_write(::eng::LogLevel::Trace, cat, __VA_ARGS__)
#define ENG_INFO(cat, ...)  ::eng::log_write(::eng::LogLevel::Info, cat, __VA_ARGS__)
#define ENG_WARN(cat, ...)  ::eng::log_write(::eng::LogLevel::Warn, cat, __VA_ARGS__)
#define ENG_ERROR(cat, ...) ::eng::log_write(::eng::LogLevel::Error, cat, __VA_ARGS__)
