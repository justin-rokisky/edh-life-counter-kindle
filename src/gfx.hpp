// gfx.hpp — geometry, an 8-bit grayscale canvas, rotated blitting, and a
// dependency-free scalable digit font.
//
// Gray convention everywhere in this file: 0 = black, 255 = white.
// The framebuffer may disagree (see device.hpp); conversion happens at the
// very last step, not here.
#pragma once

#include <cstdint>
#include <cstddef>
#include <string>
#include <vector>

namespace gfx {

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;

    constexpr int right() const { return x + w; }
    constexpr int bottom() const { return y + h; }
    constexpr bool empty() const { return w <= 0 || h <= 0; }

    constexpr bool contains(int px, int py) const {
        return px >= x && px < x + w && py >= y && py < y + h;
    }

    constexpr Rect inset(int d) const { return {x + d, y + d, w - 2 * d, h - 2 * d}; }

    // Smallest rect covering both. An empty rect is the identity.
    Rect unite(const Rect& o) const {
        if (empty()) return o;
        if (o.empty()) return *this;
        const int x0 = x < o.x ? x : o.x;
        const int y0 = y < o.y ? y : o.y;
        const int x1 = right() > o.right() ? right() : o.right();
        const int y1 = bottom() > o.bottom() ? bottom() : o.bottom();
        return {x0, y0, x1 - x0, y1 - y0};
    }

    Rect clipTo(const Rect& o) const {
        const int x0 = x > o.x ? x : o.x;
        const int y0 = y > o.y ? y : o.y;
        const int x1 = right() < o.right() ? right() : o.right();
        const int y1 = bottom() < o.bottom() ? bottom() : o.bottom();
        if (x1 <= x0 || y1 <= y0) return {};
        return {x0, y0, x1 - x0, y1 - y0};
    }
};

// Which way is "up" for the person reading a panel.
//   R0   reader sits at the bottom edge of the screen (text upright)
//   R180 reader sits at the top edge
//   R270 reader sits at the left edge
//   R90  reader sits at the right edge
enum class Rot : uint8_t { R0, R90, R180, R270 };

// Size of the reader-facing coordinate frame for a panel of screen size w x h.
constexpr int readerW(Rot r, int w, int h) {
    return (r == Rot::R90 || r == Rot::R270) ? h : w;
}
constexpr int readerH(Rot r, int w, int h) {
    return (r == Rot::R90 || r == Rot::R270) ? w : h;
}

// reader (u,v) -> screen (x,y), for a panel whose top-left is at (p.x, p.y).
void readerToScreen(Rot r, const Rect& p, int u, int v, int& x, int& y);

// screen (x,y) -> reader (u,v). Inverse of the above.
void screenToReader(Rot r, const Rect& p, int x, int y, int& u, int& v);

// ---------------------------------------------------------------------------
// Canvas — a plain 8-bit grayscale image we own and draw into.
// ---------------------------------------------------------------------------

class Canvas {
  public:
    Canvas() = default;
    Canvas(int w, int h, uint8_t fill = 255) { reset(w, h, fill); }

    void reset(int w, int h, uint8_t fill = 255);

    int width() const { return w_; }
    int height() const { return h_; }
    Rect bounds() const { return {0, 0, w_, h_}; }

    uint8_t* row(int y) { return data_.data() + static_cast<size_t>(y) * w_; }
    const uint8_t* row(int y) const { return data_.data() + static_cast<size_t>(y) * w_; }

    uint8_t at(int x, int y) const { return data_[static_cast<size_t>(y) * w_ + x]; }

    void set(int x, int y, uint8_t g) {
        if (x < 0 || y < 0 || x >= w_ || y >= h_) return;
        data_[static_cast<size_t>(y) * w_ + x] = g;
    }

    // Alpha is 0..255 coverage of colour `g` over what is already there.
    void blend(int x, int y, uint8_t g, int alpha);

    void fill(const Rect& r, uint8_t g);
    void fillAll(uint8_t g) { fill(bounds(), g); }

    // 1px-thick axis-aligned rectangle outline, `t` pixels thick, drawn inward.
    void frame(const Rect& r, uint8_t g, int t = 1);

    void hline(int x0, int x1, int y, uint8_t g, int t = 1);
    void vline(int x, int y0, int y1, uint8_t g, int t = 1);

    // Copy `src` into this canvas at screen rect `dst`, rotating by `r`.
    // `src` must already be sized readerW x readerH for that rotation.
    void blitRotated(const Canvas& src, const Rect& dst, Rot r);

  private:
    int w_ = 0, h_ = 0;
    std::vector<uint8_t> data_;
};

// ---------------------------------------------------------------------------
// Digit font
//
// Glyphs are defined as stroked skeletons (line segments and circular arcs) in
// a normalised em box, then rendered by distance field: a pixel's coverage is
// a function of its distance to the nearest stroke. This gives smooth, clean
// glyphs at any size with no font file and no dependencies, which matters
// because the only text this app draws is big numbers.
// ---------------------------------------------------------------------------

// Characters supported: '0'-'9', '-', '+', ' ', and a few letters used in the
// menu ("NEWGAMLYRSTPUDOX..."). Unsupported characters render as blank.
bool glyphSupported(char c);

// Advance width of `text` in pixels at the given em size.
int textWidth(const std::string& text, float emPx, float tracking = 0.0f);

// Cap height (the height of a digit) in pixels at a given em size.
float capHeight(float emPx);

// Draw `text` into `c` with its left edge at x and the TOP of the cap height
// at y. Returns the advance width actually drawn.
int drawText(Canvas& c, const std::string& text, int x, int y, float emPx,
             uint8_t color, float tracking = 0.0f);

// Draw `text` centred inside `box` both horizontally and vertically (on cap
// height, which is what the eye reads as centred for digits).
void drawTextCentered(Canvas& c, const std::string& text, const Rect& box,
                      float emPx, uint8_t color, float tracking = 0.0f);

// Largest em size at which `text` fits inside `box` with the given padding.
float fitEm(const std::string& text, const Rect& box, float pad, float tracking = 0.0f);

}  // namespace gfx
