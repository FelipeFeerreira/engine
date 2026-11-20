#include "core/fatal.h"

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "core/log.h"

#if defined(__linux__)
#include <execinfo.h>
#include <unistd.h>
#endif

namespace eng {
namespace {
const char* g_crash_path = nullptr;

void write_backtrace(FILE* out) {
#if defined(__linux__)
    void* frames[64];
    const int n = backtrace(frames, 64);
    backtrace_symbols_fd(frames, n, fileno(out));
#else
    std::fprintf(out, "(backtrace indisponivel nesta plataforma)\n");
#endif
}

void on_fatal_signal(int sig) {
    const char* name = "sinal";
    switch (sig) {
        case SIGSEGV: name = "SIGSEGV"; break;
        case SIGABRT: name = "SIGABRT"; break;
        case SIGFPE:  name = "SIGFPE"; break;
        case SIGILL:  name = "SIGILL"; break;
        default: break;
    }
    std::FILE* out = g_crash_path ? std::fopen(g_crash_path, "w") : stderr;
    if (out) {
        std::fprintf(out, "crash: %s (%d)\n", name, sig);
        std::fflush(out);  // sem isto o backtrace (fd direto) escreve antes do cabecalho
        write_backtrace(out);
        std::fflush(out);
        if (out != stderr) std::fclose(out);
    }
    std::signal(sig, SIG_DFL);
    std::raise(sig);
}
}  // namespace

void fatal_abort(const char* expr, const char* file, int line) {
    ENG_ERROR("assert", "falhou: %s em %s:%d", expr, file, line);
    std::fflush(stderr);
    std::abort();
}

void install_crash_handler(const char* crash_log_path) {
    g_crash_path = crash_log_path;
    std::signal(SIGSEGV, on_fatal_signal);
    std::signal(SIGABRT, on_fatal_signal);
    std::signal(SIGFPE, on_fatal_signal);
    std::signal(SIGILL, on_fatal_signal);
}
}  // namespace eng
