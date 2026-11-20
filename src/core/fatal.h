#pragma once
// Asserts e captura de crash. Em Release o log continua; o handler de sinal só roda no Linux.
namespace eng {

[[noreturn]] void fatal_abort(const char* expr, const char* file, int line);
void install_crash_handler(const char* crash_log_path);

}  // namespace eng

#define ENG_ASSERT(expr) \
    ((expr) ? static_cast<void>(0) : ::eng::fatal_abort(#expr, __FILE__, __LINE__))
