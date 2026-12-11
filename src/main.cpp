// main.cpp — event loop.
//
// Three file descriptors are polled: the touchscreen, a timer (badge expiry
// and hold repeat), and a signal fd so SIGINT/SIGTERM unwind cleanly instead
// of leaving the Kindle's UI stopped.
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <sys/signalfd.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "app.hpp"
#include "device.hpp"
#include "log.hpp"

namespace {

const char* kDefaultStatePath = "/mnt/us/extensions/edhlife/state.txt";

std::string statePath() {
    if (const char* p = ::getenv("EDH_STATE"); p && *p) return p;
    return kDefaultStatePath;
}

void loadState(app::App& a) {
    std::ifstream in(statePath());
    if (!in) {
        EDH_LOG("state: no saved state at %s", statePath().c_str());
        return;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    a.deserialise(ss.str());
    EDH_LOG("state: loaded %zu bytes from %s", ss.str().size(), statePath().c_str());
}

// Written via a temporary file and rename so a yank of the USB cable or a
// crash mid-write cannot leave a half-written state file behind.
void saveState(const app::App& a) {
    const std::string path = statePath();
    const std::string tmp = path + ".tmp";
    {
        std::ofstream out(tmp, std::ios::trunc);
        if (!out) {
            EDH_LOG("state: cannot write %s", tmp.c_str());
            return;
        }
        out << a.serialise();
        out.flush();
    }
    if (::rename(tmp.c_str(), path.c_str()) != 0) {
        EDH_LOG("state: rename to %s failed: %s", path.c_str(), std::strerror(errno));
    } else {
        EDH_LOG("state: saved");
    }
}

void armTimer(int tfd, int64_t deadlineMs, int64_t nowMs) {
    struct itimerspec its {};
    if (deadlineMs > 0) {
        int64_t delay = deadlineMs - nowMs;
        if (delay < 5) delay = 5;
        its.it_value.tv_sec = delay / 1000;
        its.it_value.tv_nsec = (delay % 1000) * 1000000;
    }
    ::timerfd_settime(tfd, 0, &its, nullptr);
}

}  // namespace

int main(int argc, char** argv) {
    bool forceNew = false;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--new") == 0) forceNew = true;
    }

    edhlog::open(::getenv("EDH_LOG_FILE"));
    EDH_LOG("=== edhlife start (built " __DATE__ " " __TIME__ ")%s", forceNew ? " --new" : "");

    dev::Display display;
    std::string err;
    if (!display.open(err)) {
        std::fprintf(stderr, "display: %s\n", err.c_str());
        EDH_LOG("display: open failed: %s", err.c_str());
        edhlog::close();
        return 1;
    }
    std::fprintf(stderr, "display: %s\n", display.describe().c_str());
    EDH_LOG("display: %s", display.describe().c_str());

    dev::Touch touch;
    if (!touch.open(app::kScreenW, app::kScreenH, err)) {
        std::fprintf(stderr, "touch: %s\n", err.c_str());
        EDH_LOG("touch: open failed: %s", err.c_str());
        edhlog::close();
        return 1;
    }
    std::fprintf(stderr, "touch: %s\n", touch.describe().c_str());
    EDH_LOG("touch: %s", touch.describe().c_str());

    app::App a;
    if (!forceNew) loadState(a);

    // Battery gauge beside the hub. Charge moves slowly, so once a minute is
    // plenty; the app only repaints when the whole-percent value changes.
    constexpr int64_t kBatteryPollMs = 60000;
    int64_t lastBatteryMs = 0;
    auto pollBattery = [&](int64_t now) {
        lastBatteryMs = now;
        std::string src;
        const int pct = dev::batteryPercent(&src);
        if (pct != a.battery()) {
            EDH_LOG("battery: %d%% (%s)", pct, src.empty() ? "no readable source" : src.c_str());
        }
        a.setBattery(pct);
    };
    pollBattery(dev::nowMs());

    // Signals arrive as readable bytes rather than as interrupts, which keeps
    // the whole loop free of async-signal-safety concerns.
    sigset_t mask;
    sigemptyset(&mask);
    sigaddset(&mask, SIGINT);
    sigaddset(&mask, SIGTERM);
    sigaddset(&mask, SIGHUP);
    ::sigprocmask(SIG_BLOCK, &mask, nullptr);
    const int sfd = ::signalfd(-1, &mask, SFD_NONBLOCK);
    const int tfd = ::timerfd_create(CLOCK_MONOTONIC, TFD_NONBLOCK);

    a.start();

    auto flush = [&]() {
        for (const auto& d : a.takeDirty()) {
            const bool flash = d.refresh == app::Refresh::Flash;
            EDH_LOG("refresh: %dx%d+%d+%d %s", d.rect.w, d.rect.h, d.rect.x, d.rect.y,
                    flash ? "flash" : "fast");
            // Snap to pure black and white for fast updates: the non-flashing
            // waveform leaves anything in between on screen as it was.
            display.push(a.screen(), d.rect, !flash);
            display.refresh(d.rect, flash);
        }
    };
    flush();

    std::vector<dev::Touch::Event> events;
    bool running = true;
    bool dirtyState = false;

    while (running && !a.wantsExit()) {
        armTimer(tfd, a.nextDeadline(), dev::nowMs());

        struct pollfd fds[3] = {
            {touch.fd(), POLLIN, 0},
            {tfd, POLLIN, 0},
            {sfd, POLLIN, 0},
        };
        const int n = ::poll(fds, 3, 1000);
        if (n < 0) {
            if (errno == EINTR) continue;
            EDH_LOG("poll failed: %s", std::strerror(errno));
            break;
        }

        const int64_t now = dev::nowMs();

        if (fds[0].revents & POLLIN) {
            events.clear();
            touch.read(events);
            for (const auto& e : events) {
                EDH_LOG("touch: %s at %d,%d",
                        e.kind == dev::Touch::Event::Kind::Down ? "down" : "up", e.x, e.y);
                if (e.kind == dev::Touch::Event::Kind::Down) {
                    a.onPressDown(e.x, e.y, e.tMs);
                    dirtyState = true;
                } else {
                    a.onRelease(e.tMs);
                }
            }
        }

        if (fds[1].revents & POLLIN) {
            uint64_t ticks = 0;
            ssize_t ignored = ::read(tfd, &ticks, sizeof ticks);
            (void)ignored;
            a.onTimer(now);
        }

        if (fds[2].revents & POLLIN) {
            struct signalfd_siginfo si {};
            if (::read(sfd, &si, sizeof si) == static_cast<ssize_t>(sizeof si)) {
                EDH_LOG("signal %u received, exiting", si.ssi_signo);
            }
            running = false;
        }

        if (now - lastBatteryMs >= kBatteryPollMs) pollBattery(now);

        // A press that is still down between polls still needs its hold steps,
        // and a finger that never lifted needs rescuing.
        a.onTimer(now);
        events.clear();
        touch.checkStuck(events);
        for (const auto& e : events) {
            if (e.kind == dev::Touch::Event::Kind::Up) {
                EDH_LOG("touch: stuck press released after timeout");
                a.onRelease(e.tMs);
            }
        }

        flush();

        // Persist once the dust settles rather than on every tap: the
        // userstore is FAT, and writing it constantly is both slow and risky.
        if (dirtyState && a.nextDeadline() == 0) {
            saveState(a);
            dirtyState = false;
        }
    }

    EDH_LOG("exiting (wantsExit=%d)", a.wantsExit() ? 1 : 0);
    saveState(a);
    touch.close();
    display.close();
    if (sfd >= 0) ::close(sfd);
    if (tfd >= 0) ::close(tfd);
    EDH_LOG("=== edhlife clean exit");
    edhlog::close();
    return 0;
}
