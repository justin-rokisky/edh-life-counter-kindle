// device.hpp — the only code that talks to the Kindle hardware.
//
// Display  : mmaps /dev/fb0 for drawing and delegates e-ink refreshes to FBInk,
//            which is the one library that knows which ioctl this particular
//            Kindle generation wants.
// Touch    : reads the zForce infrared frame via evdev and turns the raw
//            stream into debounced press/release events in screen pixels.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "gfx.hpp"

namespace dev {

int64_t nowMs();

// Battery charge 0..100, or -1 if it cannot be read. Tries the Kindle sysfs
// gauges, then the generic power_supply class, then asks powerd over lipc.
// Remembers the first source that works; `source` names it (for the log).
int batteryPercent(std::string* source = nullptr);

class Display {
  public:
    ~Display();

    bool open(std::string& err);
    void close();

    int width() const { return w_; }
    int height() const { return h_; }
    bool invertedGrayscale() const { return inverted_; }
    std::string describe() const;

    // Copy a rectangle of `src` into the framebuffer, converting gray to the
    // panel's pixel format. `pureBW` snaps to black/white, which is what the
    // fast non-flashing waveform needs in order not to leave gray fuzz behind.
    void push(const gfx::Canvas& src, const gfx::Rect& r, bool pureBW);

    // Ask the EPDC to show a rectangle. `flash` is the slow, ghost-clearing
    // update; otherwise a fast partial one.
    void refresh(const gfx::Rect& r, bool flash);

  private:
    int fbfd_ = -1;         // our own descriptor for mmap
    int fbinkFd_ = -1;      // FBInk's descriptor
    uint8_t* mem_ = nullptr;
    size_t memLen_ = 0;
    int w_ = 0, h_ = 0, stride_ = 0, bpp_ = 0;
    int xoff_ = 0, yoff_ = 0;
    bool inverted_ = false;
    bool legacy_ = false;          // einkfb rather than mxcfb
    std::string deviceName_;
};

class Touch {
  public:
    struct Event {
        enum class Kind : uint8_t { Down, Up } kind = Kind::Down;
        int x = 0, y = 0;
        int64_t tMs = 0;
    };

    ~Touch();

    // Finds the touchscreen (FBInk's scanner when available, otherwise the
    // node named by EDH_TOUCH_DEV, otherwise /dev/input/event3).
    bool open(int screenW, int screenH, std::string& err);
    void close();

    int fd() const { return fd_; }
    std::string describe() const;

    // Drain pending kernel events into `out`.
    bool read(std::vector<Event>& out);

    // Call periodically: releases a press that has been held implausibly long,
    // which is what a card or sleeve resting on the bezel looks like.
    void checkStuck(std::vector<Event>& out);

  private:
    void emitDown(std::vector<Event>& out, int64_t t);
    void emitUp(std::vector<Event>& out, int64_t t);

    int fd_ = -1;
    std::string path_, name_;
    bool grabbed_ = false;

    int screenW_ = 600, screenH_ = 800;
    int minX_ = 0, maxX_ = 4095, minY_ = 0, maxY_ = 4095;
    bool swapXY_ = false, flipX_ = false, flipY_ = false;

    // Current contact.
    int rawX_ = 0, rawY_ = 0;
    bool haveX_ = false, haveY_ = false;
    bool down_ = false;
    int downX_ = 0, downY_ = 0;
    int64_t downMs_ = 0;
    int64_t lastUpMs_ = 0;
    bool suppressed_ = false;  // this contact was rejected; ignore until release

    static constexpr int64_t kRefractoryMs = 90;
    static constexpr int64_t kMaxPressMs = 12000;
};

}  // namespace dev
