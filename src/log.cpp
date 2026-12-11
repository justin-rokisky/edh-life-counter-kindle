#include "log.hpp"

#if EDH_LOGGING

#include <fcntl.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <initializer_list>

namespace edhlog {
namespace {

int g_fd = -1;

// Async-signal-safe: only write(2) and a hand-rolled integer format.
void fatalHandler(int sig) {
    if (g_fd >= 0) {
        char buf[64] = "FATAL: caught signal ";
        size_t n = std::strlen(buf);
        char digits[12];
        int d = 0, v = sig;
        do {
            digits[d++] = static_cast<char>('0' + v % 10);
            v /= 10;
        } while (v && d < 11);
        while (d) buf[n++] = digits[--d];
        buf[n++] = '\n';
        ssize_t ignored = ::write(g_fd, buf, n);
        (void)ignored;
        ::fsync(g_fd);
    }
    // Restore the default action and re-raise so the exit status is honest.
    ::signal(sig, SIG_DFL);
    ::raise(sig);
}

}  // namespace

void open(const char* path) {
    if (!path || !*path || g_fd >= 0) return;
    g_fd = ::open(path, O_WRONLY | O_CREAT | O_APPEND | O_CLOEXEC, 0644);
    if (g_fd < 0) return;

    for (int sig : {SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT}) ::signal(sig, fatalHandler);
}

void close() {
    if (g_fd >= 0) {
        ::fsync(g_fd);
        ::close(g_fd);
        g_fd = -1;
    }
}

bool enabled() { return g_fd >= 0; }

void write(const char* fmt, ...) {
    if (g_fd < 0) return;

    char line[512];
    struct timespec wall {}, mono {};
    ::clock_gettime(CLOCK_REALTIME, &wall);
    ::clock_gettime(CLOCK_MONOTONIC, &mono);
    struct tm tm {};
    ::localtime_r(&wall.tv_sec, &tm);

    int n = std::snprintf(line, sizeof line, "%02d:%02d:%02d.%03ld [%ld.%03ld] ", tm.tm_hour,
                          tm.tm_min, tm.tm_sec, wall.tv_nsec / 1000000L,
                          static_cast<long>(mono.tv_sec), mono.tv_nsec / 1000000L);
    if (n < 0) n = 0;

    va_list ap;
    va_start(ap, fmt);
    int m = std::vsnprintf(line + n, sizeof line - static_cast<size_t>(n) - 1, fmt, ap);
    va_end(ap);
    if (m < 0) m = 0;
    size_t len = static_cast<size_t>(n) + static_cast<size_t>(m);
    if (len > sizeof line - 2) len = sizeof line - 2;
    line[len++] = '\n';

    ssize_t ignored = ::write(g_fd, line, len);
    (void)ignored;
}

}  // namespace edhlog

#endif  // EDH_LOGGING
