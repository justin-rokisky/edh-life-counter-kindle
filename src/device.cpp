#include "device.hpp"

#include <fcntl.h>
#include <linux/fb.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "log.hpp"

#if EDH_USE_FBINK
#include <fbink.h>
#endif

namespace dev {
namespace {

bool envFlag(const char* name) {
    const char* v = ::getenv(name);
    return v && *v && *v != '0';
}

}  // namespace

int64_t nowMs() {
    struct timespec ts {};
    ::clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<int64_t>(ts.tv_sec) * 1000 + ts.tv_nsec / 1000000;
}

// ---------------------------------------------------------------------------
// Battery
// ---------------------------------------------------------------------------

namespace {

// First integer in `s`, or -1. Tolerates "87", "87%", " 87\n".
int leadingInt(const char* s) {
    while (*s && !std::isdigit(static_cast<unsigned char>(*s))) ++s;
    if (!*s) return -1;
    int v = 0;
    while (std::isdigit(static_cast<unsigned char>(*s))) v = v * 10 + (*s++ - '0');
    return v;
}

int readFirstInt(const char* path, bool isCommand) {
    FILE* f = isCommand ? ::popen(path, "r") : std::fopen(path, "r");
    if (!f) return -1;
    char buf[64] = {0};
    const bool ok = std::fgets(buf, sizeof buf, f) != nullptr;
    if (isCommand) ::pclose(f);
    else std::fclose(f);
    const int v = ok ? leadingInt(buf) : -1;
    return (v >= 0 && v <= 100) ? v : -1;
}

struct BatterySource {
    const char* path;
    bool isCommand;
};

const BatterySource kBatterySources[] = {
    {"/sys/devices/system/yoshi_battery/yoshi_battery0/battery_capacity", false},  // K5: Touch, PW1
    {"/sys/devices/system/wario_battery/wario_battery0/battery_capacity", false},  // PW2 and later
    {"/sys/class/power_supply/max77696-battery/capacity", false},
    {"/sys/class/power_supply/battery/capacity", false},
    {"lipc-get-prop com.lab126.powerd battLevel 2>/dev/null", true},
    {"gasgauge-info -c 2>/dev/null", true},
};

}  // namespace

int batteryPercent(std::string* source) {
    constexpr int kCount = static_cast<int>(sizeof kBatterySources / sizeof kBatterySources[0]);
    static int known = -1;  // index of the source that worked last time

    if (known >= 0) {
        const int v = readFirstInt(kBatterySources[known].path, kBatterySources[known].isCommand);
        if (v >= 0) {
            if (source) *source = kBatterySources[known].path;
            return v;
        }
        known = -1;  // stopped working; search again
    }
    for (int i = 0; i < kCount; ++i) {
        const int v = readFirstInt(kBatterySources[i].path, kBatterySources[i].isCommand);
        if (v >= 0) {
            known = i;
            if (source) *source = kBatterySources[i].path;
            return v;
        }
    }
    if (source) source->clear();
    return -1;
}

// ---------------------------------------------------------------------------
// Display
// ---------------------------------------------------------------------------

Display::~Display() { close(); }

bool Display::open(std::string& err) {
#if EDH_USE_FBINK
    FBInkConfig cfg{};
    cfg.is_quiet = true;
    fbinkFd_ = fbink_open();
    if (fbinkFd_ < 0) {
        err = "fbink_open() failed";
        return false;
    }
    if (fbink_init(fbinkFd_, &cfg) < 0) {
        err = "fbink_init() failed";
        return false;
    }
    FBInkState st{};
    fbink_get_state(&cfg, &st);
    inverted_ = st.inverted_grayscale;
    legacy_ = st.is_kindle_legacy;
    deviceName_ = st.device_name ? st.device_name : "?";
    EDH_LOG("fbink: %s device=%s codename=%s id=%u legacy=%d inverted=%d "
            "screen=%ux%u bpp=%u rotate=%u",
            fbink_version(), deviceName_.c_str(), st.device_codename,
            static_cast<unsigned>(st.device_id), st.is_kindle_legacy ? 1 : 0,
            st.inverted_grayscale ? 1 : 0, st.screen_width, st.screen_height, st.bpp,
            static_cast<unsigned>(st.current_rota));
#else
    err =
        "built without FBInk: there is no safe way to trigger an e-ink refresh. "
        "Rebuild with FBINK_DIR=/path/to/FBInk";
    return false;
#endif

    const char* node = ::getenv("EDH_FB");
    fbfd_ = ::open(node && *node ? node : "/dev/fb0", O_RDWR);
    if (fbfd_ < 0) {
        err = "cannot open framebuffer";
        return false;
    }

    struct fb_var_screeninfo var {};
    struct fb_fix_screeninfo fix {};
    if (::ioctl(fbfd_, FBIOGET_VSCREENINFO, &var) < 0 ||
        ::ioctl(fbfd_, FBIOGET_FSCREENINFO, &fix) < 0) {
        err = "FBIOGET_*SCREENINFO failed";
        return false;
    }

    w_ = static_cast<int>(var.xres);
    h_ = static_cast<int>(var.yres);
    bpp_ = static_cast<int>(var.bits_per_pixel);
    stride_ = static_cast<int>(fix.line_length);
    xoff_ = static_cast<int>(var.xoffset);
    yoff_ = static_cast<int>(var.yoffset);
    EDH_LOG("fb: id=%s xres=%u yres=%u virt=%ux%u off=%u,%u bpp=%u gray=%u rotate=%u "
            "line_length=%u smem_len=%u",
            fix.id, var.xres, var.yres, var.xres_virtual, var.yres_virtual, var.xoffset,
            var.yoffset, var.bits_per_pixel, var.grayscale, var.rotate, fix.line_length,
            fix.smem_len);

    if (bpp_ != 8 && bpp_ != 16) {
        char buf[128];
        std::snprintf(buf, sizeof buf,
                      "unsupported framebuffer depth %dbpp; try `fbdepth -d 8` first", bpp_);
        err = buf;
        return false;
    }

    // Env overrides, for when the probe guesses wrong on an unfamiliar unit.
    if (envFlag("EDH_INVERT")) inverted_ = true;
    if (envFlag("EDH_NO_INVERT")) inverted_ = false;
    EDH_LOG("fb: palette %s (EDH_INVERT=%d EDH_NO_INVERT=%d)",
            inverted_ ? "inverted" : "normal", envFlag("EDH_INVERT") ? 1 : 0,
            envFlag("EDH_NO_INVERT") ? 1 : 0);

    memLen_ = static_cast<size_t>(stride_) * (h_ + yoff_);
    void* p = ::mmap(nullptr, memLen_, PROT_READ | PROT_WRITE, MAP_SHARED, fbfd_, 0);
    if (p == MAP_FAILED) {
        err = "mmap of framebuffer failed";
        return false;
    }
    mem_ = static_cast<uint8_t*>(p);
    return true;
}

void Display::close() {
    if (mem_) {
        ::munmap(mem_, memLen_);
        mem_ = nullptr;
    }
    if (fbfd_ >= 0) {
        ::close(fbfd_);
        fbfd_ = -1;
    }
#if EDH_USE_FBINK
    if (fbinkFd_ >= 0) {
        fbink_close(fbinkFd_);
        fbinkFd_ = -1;
    }
#endif
}

std::string Display::describe() const {
    char buf[256];
    std::snprintf(buf, sizeof buf, "%s %dx%d %dbpp stride=%d driver=%s palette=%s",
                  deviceName_.empty() ? "?" : deviceName_.c_str(), w_, h_, bpp_, stride_,
                  legacy_ ? "einkfb(legacy)" : "mxcfb", inverted_ ? "inverted" : "normal");
    return buf;
}

void Display::push(const gfx::Canvas& src, const gfx::Rect& rect, bool pureBW) {
    if (!mem_) return;
    const gfx::Rect r = rect.clipTo({0, 0, std::min(w_, src.width()), std::min(h_, src.height())});
    if (r.empty()) return;

    for (int y = r.y; y < r.bottom(); ++y) {
        const uint8_t* s = src.row(y) + r.x;
        uint8_t* d = mem_ + static_cast<size_t>(y + yoff_) * stride_;

        if (bpp_ == 8) {
            uint8_t* out = d + (r.x + xoff_);
            for (int i = 0; i < r.w; ++i) {
                uint8_t g = s[i];
                if (pureBW) g = g < 128 ? 0 : 255;
                out[i] = inverted_ ? static_cast<uint8_t>(255 - g) : g;
            }
        } else {  // 16bpp RGB565
            auto* out = reinterpret_cast<uint16_t*>(d) + (r.x + xoff_);
            for (int i = 0; i < r.w; ++i) {
                uint8_t g = s[i];
                if (pureBW) g = g < 128 ? 0 : 255;
                if (inverted_) g = static_cast<uint8_t>(255 - g);
                out[i] = static_cast<uint16_t>(((g & 0xF8) << 8) | ((g & 0xFC) << 3) | (g >> 3));
            }
        }
    }
}

void Display::refresh(const gfx::Rect& r, bool flash) {
#if EDH_USE_FBINK
    if (fbinkFd_ < 0 || r.empty()) return;

    FBInkConfig cfg{};
    cfg.is_quiet = true;
    cfg.is_flashing = flash;
    // On devices that expose waveform selection, DU is the fast black-and-white
    // mode; FBInk substitutes GC16 when a flash is requested, and ignores the
    // field entirely on the legacy einkfb driver.
    cfg.wfm_mode = flash ? WFM_GC16 : WFM_DU;

    // Note the argument order: top, left, width, height.
    const int rc =
        fbink_refresh(fbinkFd_, static_cast<uint32_t>(r.y), static_cast<uint32_t>(r.x),
                      static_cast<uint32_t>(r.w), static_cast<uint32_t>(r.h), &cfg);
    if (rc < 0) EDH_LOG("fbink_refresh failed rc=%d", rc);
    if (flash) fbink_wait_for_complete(fbinkFd_, LAST_MARKER);
#else
    (void)r;
    (void)flash;
#endif
}

// ---------------------------------------------------------------------------
// Touch
// ---------------------------------------------------------------------------

Touch::~Touch() { close(); }

bool Touch::open(int screenW, int screenH, std::string& err) {
    screenW_ = screenW;
    screenH_ = screenH;

    if (const char* p = ::getenv("EDH_TOUCH_DEV"); p && *p) {
        path_ = p;
        fd_ = ::open(p, O_RDONLY | O_NONBLOCK);
    }

#if EDH_USE_FBINK && defined(FBINK_FEATURE_INPUT)
    if (fd_ < 0) {
        size_t count = 0;
        FBInkInputDevice* devs =
            fbink_input_scan(INPUT_TOUCHSCREEN, static_cast<INPUT_DEVICE_TYPE_E>(0),
                             static_cast<INPUT_SETTINGS_TYPE_E>(0), &count);
        EDH_LOG("touch: fbink_input_scan found %zu device(s)", devs ? count : 0);
        if (devs) {
            for (size_t i = 0; i < count; ++i) {
                EDH_LOG("touch:   %s (%s) type=0x%x matched=%d", devs[i].path, devs[i].name,
                        static_cast<unsigned>(devs[i].type), devs[i].matched ? 1 : 0);
                if (devs[i].matched) {
                    path_ = devs[i].path;
                    name_ = devs[i].name;
                    break;
                }
            }
            ::free(devs);
        }
        if (!path_.empty()) fd_ = ::open(path_.c_str(), O_RDONLY | O_NONBLOCK);
    }
#endif

    if (fd_ < 0) {  // the Kindle Touch's zForce frame, by convention
        path_ = "/dev/input/event3";
        fd_ = ::open(path_.c_str(), O_RDONLY | O_NONBLOCK);
    }
    if (fd_ < 0) {
        err = "cannot open a touch input device (tried " + path_ + ")";
        return false;
    }

    if (name_.empty()) {
        char buf[128] = {0};
        if (::ioctl(fd_, EVIOCGNAME(sizeof buf - 1), buf) >= 0) name_ = buf;
    }

    // Real axis ranges; never assume 0..4095.
    struct input_absinfo abs {};
    if (::ioctl(fd_, EVIOCGABS(ABS_X), &abs) >= 0 && abs.maximum > abs.minimum) {
        minX_ = abs.minimum;
        maxX_ = abs.maximum;
    } else if (::ioctl(fd_, EVIOCGABS(ABS_MT_POSITION_X), &abs) >= 0 &&
               abs.maximum > abs.minimum) {
        minX_ = abs.minimum;
        maxX_ = abs.maximum;
    }
    if (::ioctl(fd_, EVIOCGABS(ABS_Y), &abs) >= 0 && abs.maximum > abs.minimum) {
        minY_ = abs.minimum;
        maxY_ = abs.maximum;
    } else if (::ioctl(fd_, EVIOCGABS(ABS_MT_POSITION_Y), &abs) >= 0 &&
               abs.maximum > abs.minimum) {
        minY_ = abs.minimum;
        maxY_ = abs.maximum;
    }

    swapXY_ = envFlag("EDH_TOUCH_SWAP");
    flipX_ = envFlag("EDH_TOUCH_FLIPX");
    flipY_ = envFlag("EDH_TOUCH_FLIPY");

    // Take the device exclusively, or the Kindle framework also sees our taps
    // and pops up its own chrome over the app.
    grabbed_ = ::ioctl(fd_, EVIOCGRAB, 1) >= 0;
    EDH_LOG("touch: opened %s name=%s x=%d..%d y=%d..%d swap=%d flipx=%d flipy=%d grab=%s",
            path_.c_str(), name_.c_str(), minX_, maxX_, minY_, maxY_, swapXY_ ? 1 : 0,
            flipX_ ? 1 : 0, flipY_ ? 1 : 0, grabbed_ ? "ok" : std::strerror(errno));
    return true;
}

std::string Touch::describe() const {
    char buf[200];
    std::snprintf(buf, sizeof buf, "%s (%s) x=%d..%d y=%d..%d%s%s%s", path_.c_str(),
                  name_.c_str(), minX_, maxX_, minY_, maxY_, swapXY_ ? " swap" : "",
                  flipX_ ? " flipx" : "", flipY_ ? " flipy" : "");
    return buf;
}

void Touch::close() {
    if (fd_ >= 0) {
        if (grabbed_) ::ioctl(fd_, EVIOCGRAB, 0);
        ::close(fd_);
        fd_ = -1;
    }
}

void Touch::emitDown(std::vector<Event>& out, int64_t t) {
    int rx = rawX_, ry = rawY_;
    if (swapXY_) std::swap(rx, ry);

    const int spanX = std::max(1, maxX_ - minX_);
    const int spanY = std::max(1, maxY_ - minY_);
    int x = static_cast<int>(static_cast<int64_t>(rx - minX_) * (screenW_ - 1) / spanX);
    int y = static_cast<int>(static_cast<int64_t>(ry - minY_) * (screenH_ - 1) / spanY);
    if (flipX_) x = screenW_ - 1 - x;
    if (flipY_) y = screenH_ - 1 - y;

    x = std::clamp(x, 0, screenW_ - 1);
    y = std::clamp(y, 0, screenH_ - 1);
    EDH_LOG("touch: raw %d,%d -> screen %d,%d", rawX_, rawY_, x, y);

    down_ = true;
    downX_ = x;
    downY_ = y;
    downMs_ = t;
    out.push_back({Event::Kind::Down, x, y, t});
}

void Touch::emitUp(std::vector<Event>& out, int64_t t) {
    down_ = false;
    lastUpMs_ = t;
    out.push_back({Event::Kind::Up, downX_, downY_, t});
}

bool Touch::read(std::vector<Event>& out) {
    if (fd_ < 0) return false;

    struct input_event ev[64];
    bool pendingDown = false, pendingUp = false;

    for (;;) {
        const ssize_t n = ::read(fd_, ev, sizeof ev);
        if (n <= 0) break;
        const size_t count = static_cast<size_t>(n) / sizeof(struct input_event);

        for (size_t i = 0; i < count; ++i) {
            const auto& e = ev[i];
            switch (e.type) {
                case EV_ABS:
                    if (e.code == ABS_X || e.code == ABS_MT_POSITION_X) {
                        rawX_ = e.value;
                        haveX_ = true;
                    } else if (e.code == ABS_Y || e.code == ABS_MT_POSITION_Y) {
                        rawY_ = e.value;
                        haveY_ = true;
                    } else if (e.code == ABS_MT_TRACKING_ID) {
                        if (e.value < 0) pendingUp = true;
                        else pendingDown = true;
                    }
                    break;

                case EV_KEY:
                    if (e.code == BTN_TOUCH) {
                        if (e.value) pendingDown = true;
                        else pendingUp = true;
                    }
                    break;

                case EV_SYN:
                    if (e.code != SYN_REPORT) break;
                    {
                        const int64_t t = nowMs();
                        if (pendingUp && down_) {
                            if (!suppressed_) emitUp(out, t);
                            down_ = false;
                            suppressed_ = false;
                            lastUpMs_ = t;
                        } else if (pendingDown && !down_ && haveX_ && haveY_) {
                            // Infrared frames bounce; ignore a new contact that
                            // arrives immediately after the last one lifted.
                            if (t - lastUpMs_ < kRefractoryMs) {
                                EDH_LOG("touch: bounce ignored (%lld ms after release)",
                                        static_cast<long long>(t - lastUpMs_));
                                suppressed_ = true;
                                down_ = true;
                                downMs_ = t;
                            } else {
                                emitDown(out, t);
                            }
                        }
                        pendingDown = pendingUp = false;
                    }
                    break;

                default:
                    break;
            }
        }
    }
    return true;
}

void Touch::checkStuck(std::vector<Event>& out) {
    if (!down_) return;
    const int64_t t = nowMs();
    if (t - downMs_ < kMaxPressMs) return;
    if (!suppressed_) emitUp(out, t);
    down_ = false;
    suppressed_ = true;  // stay quiet until the object actually lifts
}

}  // namespace dev
