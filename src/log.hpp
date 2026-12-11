// log.hpp — optional diagnostic log for device builds.
//
// Two switches:
//
//   Compile time  EDH_LOGGING=1 compiles logging in; EDH_LOGGING=0 (the
//                 release build, `make package LOG=0`) turns every EDH_LOG
//                 call into nothing — no code, no file, no cost.
//   Run time      Even when compiled in, nothing is written unless
//                 log::open() is given a path. The launcher passes one via
//                 EDH_LOG_FILE only while the `debug` marker file exists next
//                 to bin/, so logging can be flipped from the KUAL menu.
//
// Lines are timestamped and flushed immediately, so the file is complete up to
// the moment of a crash. Fatal signals are recorded before the process dies.
#pragma once

#ifndef EDH_LOGGING
#define EDH_LOGGING 0
#endif

namespace edhlog {

#if EDH_LOGGING
// Open (append) the log at `path`. Null or empty leaves logging off.
void open(const char* path);
void close();
bool enabled();
void write(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#else
inline void open(const char*) {}
inline void close() {}
inline bool enabled() { return false; }
#endif

}  // namespace edhlog

#if EDH_LOGGING
#define EDH_LOG(...)                                       \
    do {                                                   \
        if (::edhlog::enabled()) ::edhlog::write(__VA_ARGS__); \
    } while (0)
#else
#define EDH_LOG(...) \
    do {             \
    } while (0)
#endif
