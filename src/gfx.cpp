#include "gfx.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace gfx {
namespace {

constexpr float kPi = 3.14159265358979323846f;

inline float deg(float radians) { return radians * 180.0f / kPi; }

// Design-space metrics. Glyphs are authored in a box where x runs 0..0.62 and
// y runs 0.10 (top of a capital) to 0.90 (baseline). One "em" is the unit.
constexpr float kAdvance = 0.62f;
constexpr float kCapTop = 0.10f;
constexpr float kCapBottom = 0.90f;
constexpr float kCapHeight = kCapBottom - kCapTop;  // 0.80
constexpr float kHalfStroke = 0.079f;

struct Seg {
    float x0, y0, x1, y1;
};

// Circular arc in a y-down coordinate system: a point at angle `a` sits at
// (cx + r*cos a, cy + r*sin a), so a=0 is right, 90 is down, 270 is up.
// The stroke covers the angular interval [a0, a1] with a1 > a0.
struct Arc {
    float cx, cy, r, a0, a1;
};

struct Glyph {
    std::vector<Seg> segs;
    std::vector<Arc> arcs;
};

// --- stroke helpers, to keep the glyph table readable ----------------------
inline Seg S(float x0, float y0, float x1, float y1) { return {x0, y0, x1, y1}; }
inline Seg V(float x, float y0, float y1) { return {x, y0, x, y1}; }
inline Seg H(float y, float x0, float x1) { return {x0, y, x1, y}; }
inline Arc A(float cx, float cy, float r, float a0, float a1) { return {cx, cy, r, a0, a1}; }

// Common construction points for a condensed geometric face.
constexpr float L = 0.11f;    // left stroke centre
constexpr float R = 0.51f;    // right stroke centre
constexpr float CX = 0.31f;   // horizontal centre
constexpr float T = 0.10f;    // top
constexpr float B = 0.90f;    // bottom
constexpr float MID = 0.50f;  // vertical centre
constexpr float BR = 0.20f;   // bowl radius (spans L..R)

const std::unordered_map<char, Glyph>& glyphTable() {
    static const std::unordered_map<char, Glyph> table = [] {
        std::unordered_map<char, Glyph> t;

        // ---- digits ----
        t['0'] = {{V(L, 0.30f, 0.70f), V(R, 0.30f, 0.70f)},
                  {A(CX, 0.30f, BR, 180, 360), A(CX, 0.70f, BR, 0, 180)}};

        t['1'] = {{V(CX, T, B), S(0.15f, 0.27f, CX, T)}, {}};

        t['2'] = {{S(0.498f, 0.388f, 0.13f, B), H(B, L, R)},
                  {A(CX, 0.32f, BR, 185, 380)}};

        t['3'] = {{}, {A(CX, 0.31f, BR, 190, 470), A(CX, 0.69f, BR, 250, 530)}};

        t['4'] = {{V(0.42f, T, B), S(0.42f, 0.12f, 0.10f, 0.66f), H(0.66f, 0.10f, 0.54f)}, {}};

        t['5'] = {{H(T, 0.13f, R), V(0.13f, T, 0.46f), S(0.13f, 0.46f, 0.28f, 0.44f)},
                  {A(0.30f, 0.645f, 0.205f, 275, 530)}};

        t['6'] = {{V(L, 0.32f, 0.68f)},
                  {A(CX, 0.68f, BR, 0, 360), A(CX, 0.32f, BR, 180, 290)}};

        t['7'] = {{H(T, L, R), S(R, 0.12f, 0.20f, B)}, {}};

        t['8'] = {{}, {A(CX, 0.305f, 0.195f, 0, 360), A(CX, 0.695f, 0.205f, 0, 360)}};

        t['9'] = {{V(R, 0.32f, 0.68f)},
                  {A(CX, 0.32f, BR, 0, 360), A(CX, 0.68f, BR, 0, 110)}};

        // ---- signs ----
        t['-'] = {{H(MID, 0.10f, 0.52f)}, {}};
        t['+'] = {{H(MID, 0.10f, 0.52f), V(CX, 0.29f, 0.71f)}, {}};
        t[' '] = {{}, {}};

        // ---- letters used by the menu ----
        t['A'] = {{S(L, B, CX, T), S(CX, T, R, B), H(0.64f, 0.19f, 0.43f)}, {}};

        t['B'] = {{V(0.13f, T, B), H(T, 0.13f, 0.30f), H(MID, 0.13f, 0.30f), H(B, 0.13f, 0.30f)},
                  {A(0.30f, 0.30f, BR, 270, 450), A(0.30f, 0.70f, BR, 270, 450)}};

        t['C'] = {{V(L, 0.30f, 0.70f)},
                  {A(CX, 0.30f, BR, 180, 350), A(CX, 0.70f, BR, 10, 180)}};

        t['D'] = {{V(0.13f, T, B), H(T, 0.13f, CX), H(B, 0.13f, CX), V(R, 0.30f, 0.70f)},
                  {A(CX, 0.30f, BR, 270, 360), A(CX, 0.70f, BR, 0, 90)}};

        t['E'] = {{V(0.13f, T, B), H(T, 0.13f, 0.50f), H(MID, 0.13f, 0.45f), H(B, 0.13f, 0.50f)}, {}};

        t['F'] = {{V(0.13f, T, B), H(T, 0.13f, 0.50f), H(MID, 0.13f, 0.45f)}, {}};

        t['G'] = {{V(L, 0.30f, 0.70f), H(0.55f, 0.34f, R), V(R, 0.55f, 0.70f)},
                  {A(CX, 0.30f, BR, 180, 350), A(CX, 0.70f, BR, 10, 180)}};

        t['H'] = {{V(L, T, B), V(R, T, B), H(MID, L, R)}, {}};

        t['I'] = {{V(CX, T, B)}, {}};

        t['J'] = {{V(0.47f, T, 0.70f)}, {A(0.27f, 0.70f, BR, 0, 180)}};

        t['K'] = {{V(0.13f, T, B), S(0.13f, 0.55f, R, T), S(0.22f, 0.46f, R, B)}, {}};

        t['L'] = {{V(0.13f, T, B), H(B, 0.13f, 0.50f)}, {}};

        t['M'] = {{V(0.11f, T, B), V(0.51f, T, B), S(0.11f, T, CX, 0.52f), S(CX, 0.52f, 0.51f, T)}, {}};

        t['N'] = {{V(0.12f, T, B), V(0.50f, T, B), S(0.12f, T, 0.50f, B)}, {}};

        t['O'] = {{V(L, 0.30f, 0.70f), V(R, 0.30f, 0.70f)},
                  {A(CX, 0.30f, BR, 180, 360), A(CX, 0.70f, BR, 0, 180)}};

        t['P'] = {{V(0.13f, T, B), H(T, 0.13f, CX), H(MID, 0.13f, CX)},
                  {A(CX, 0.30f, BR, 270, 450)}};

        t['Q'] = {{V(L, 0.30f, 0.70f), V(R, 0.30f, 0.70f), S(0.36f, 0.68f, 0.54f, 0.94f)},
                  {A(CX, 0.30f, BR, 180, 360), A(CX, 0.70f, BR, 0, 180)}};

        t['R'] = {{V(0.13f, T, B), H(T, 0.13f, CX), H(MID, 0.13f, CX), S(0.30f, MID, R, B)},
                  {A(CX, 0.30f, BR, 270, 450)}};

        t['S'] = {{S(0.122f, 0.368f, 0.498f, 0.632f)},
                  {A(CX, 0.30f, BR, 160, 350), A(CX, 0.70f, BR, 340, 560)}};

        t['T'] = {{H(T, L, R), V(CX, T, B)}, {}};

        t['U'] = {{V(L, T, 0.70f), V(R, T, 0.70f)}, {A(CX, 0.70f, BR, 0, 180)}};

        t['V'] = {{S(L, T, CX, B), S(R, T, CX, B)}, {}};

        t['W'] = {{S(0.09f, T, 0.20f, B), S(0.20f, B, CX, 0.40f), S(CX, 0.40f, 0.42f, B),
                   S(0.42f, B, 0.53f, T)},
                  {}};

        t['X'] = {{S(L, T, R, B), S(R, T, L, B)}, {}};

        t['Y'] = {{S(L, T, CX, MID), S(R, T, CX, MID), V(CX, MID, B)}, {}};

        t['Z'] = {{H(T, L, R), S(R, 0.12f, L, 0.88f), H(B, L, R)}, {}};

        return t;
    }();
    return table;
}

const Glyph* findGlyph(char c) {
    const auto& t = glyphTable();
    auto it = t.find(c);
    return it == t.end() ? nullptr : &it->second;
}

// --- distance functions ----------------------------------------------------

float distToSeg(float px, float py, const Seg& s) {
    const float vx = s.x1 - s.x0, vy = s.y1 - s.y0;
    const float wx = px - s.x0, wy = py - s.y0;
    const float len2 = vx * vx + vy * vy;
    float t = len2 > 0.0f ? (wx * vx + wy * vy) / len2 : 0.0f;
    t = std::clamp(t, 0.0f, 1.0f);
    const float dx = wx - t * vx, dy = wy - t * vy;
    return std::sqrt(dx * dx + dy * dy);
}

float distToArc(float px, float py, const Arc& a) {
    const float dx = px - a.cx, dy = py - a.cy;
    const float len = std::sqrt(dx * dx + dy * dy);

    float ang = deg(std::atan2(dy, dx));
    if (ang < 0.0f) ang += 360.0f;
    // Unwrap into the arc's interval, which may run past 360.
    while (ang < a.a0) ang += 360.0f;

    if (ang <= a.a1) return std::fabs(len - a.r);

    // Outside the sweep: fall back to the nearer endpoint.
    const float r0 = a.a0 * kPi / 180.0f, r1 = a.a1 * kPi / 180.0f;
    const float e0x = a.cx + a.r * std::cos(r0), e0y = a.cy + a.r * std::sin(r0);
    const float e1x = a.cx + a.r * std::cos(r1), e1y = a.cy + a.r * std::sin(r1);
    const float d0 = std::hypot(px - e0x, py - e0y);
    const float d1 = std::hypot(px - e1x, py - e1y);
    return std::min(d0, d1);
}

float distToGlyph(float px, float py, const Glyph& g) {
    float best = 1e9f;
    for (const auto& s : g.segs) best = std::min(best, distToSeg(px, py, s));
    for (const auto& a : g.arcs) best = std::min(best, distToArc(px, py, a));
    return best;
}

// --- rasterised glyph cache ------------------------------------------------

struct Raster {
    int w = 0, h = 0;
    int offX = 0, offY = 0;  // relative to (pen x, cap-top y)
    std::vector<uint8_t> alpha;
};

uint64_t cacheKey(char c, float emPx) {
    const uint32_t q = static_cast<uint32_t>(emPx * 4.0f + 0.5f);  // quarter-pixel buckets
    return (static_cast<uint64_t>(static_cast<unsigned char>(c)) << 32) | q;
}

const Raster* rasterise(char c, float emPx) {
    static std::unordered_map<uint64_t, Raster> cache;

    const uint64_t key = cacheKey(c, emPx);
    auto it = cache.find(key);
    if (it != cache.end()) return &it->second;

    const Glyph* g = findGlyph(c);
    if (!g) return nullptr;

    Raster r;
    if (g->segs.empty() && g->arcs.empty()) {  // space
        cache.emplace(key, r);
        return &cache.at(key);
    }

    // Design-space bounds of the skeleton, grown by the stroke radius.
    float minX = 1e9f, minY = 1e9f, maxX = -1e9f, maxY = -1e9f;
    auto grow = [&](float x, float y) {
        minX = std::min(minX, x);
        maxX = std::max(maxX, x);
        minY = std::min(minY, y);
        maxY = std::max(maxY, y);
    };
    for (const auto& s : g->segs) {
        grow(s.x0, s.y0);
        grow(s.x1, s.y1);
    }
    for (const auto& a : g->arcs) {
        grow(a.cx - a.r, a.cy - a.r);
        grow(a.cx + a.r, a.cy + a.r);
    }
    const float pad = kHalfStroke + 1.5f / emPx;
    minX -= pad;
    maxX += pad;
    minY -= pad;
    maxY += pad;

    // Pixel box, positioned relative to the pen (design x=0) and cap top
    // (design y = kCapTop).
    const int x0 = static_cast<int>(std::floor(minX * emPx));
    const int y0 = static_cast<int>(std::floor((minY - kCapTop) * emPx));
    const int x1 = static_cast<int>(std::ceil(maxX * emPx));
    const int y1 = static_cast<int>(std::ceil((maxY - kCapTop) * emPx));

    r.offX = x0;
    r.offY = y0;
    r.w = x1 - x0;
    r.h = y1 - y0;
    r.alpha.assign(static_cast<size_t>(r.w) * r.h, 0);

    const float halfPx = kHalfStroke * emPx;
    for (int py = 0; py < r.h; ++py) {
        for (int px = 0; px < r.w; ++px) {
            // Pixel centre back in design space.
            const float dx = (static_cast<float>(x0 + px) + 0.5f) / emPx;
            const float dy = (static_cast<float>(y0 + py) + 0.5f) / emPx + kCapTop;
            const float d = distToGlyph(dx, dy, *g) * emPx;  // distance in pixels
            const float cov = std::clamp(halfPx - d + 0.5f, 0.0f, 1.0f);
            r.alpha[static_cast<size_t>(py) * r.w + px] =
                static_cast<uint8_t>(cov * 255.0f + 0.5f);
        }
    }

    cache.emplace(key, std::move(r));
    return &cache.at(key);
}

}  // namespace

// ---------------------------------------------------------------------------
// Geometry
// ---------------------------------------------------------------------------

void readerToScreen(Rot r, const Rect& p, int u, int v, int& x, int& y) {
    switch (r) {
        case Rot::R0:
            x = p.x + u;
            y = p.y + v;
            break;
        case Rot::R180:
            x = p.x + (p.w - 1) - u;
            y = p.y + (p.h - 1) - v;
            break;
        case Rot::R90:  // reader sits at the screen's right edge
            x = p.x + v;
            y = p.y + (p.h - 1) - u;
            break;
        case Rot::R270:  // reader sits at the screen's left edge
            x = p.x + (p.w - 1) - v;
            y = p.y + u;
            break;
    }
}

void screenToReader(Rot r, const Rect& p, int x, int y, int& u, int& v) {
    const int lx = x - p.x, ly = y - p.y;
    switch (r) {
        case Rot::R0:
            u = lx;
            v = ly;
            break;
        case Rot::R180:
            u = (p.w - 1) - lx;
            v = (p.h - 1) - ly;
            break;
        case Rot::R90:
            u = (p.h - 1) - ly;
            v = lx;
            break;
        case Rot::R270:
            u = ly;
            v = (p.w - 1) - lx;
            break;
    }
}

// ---------------------------------------------------------------------------
// Canvas
// ---------------------------------------------------------------------------

void Canvas::reset(int w, int h, uint8_t fillValue) {
    w_ = w;
    h_ = h;
    data_.assign(static_cast<size_t>(w) * h, fillValue);
}

void Canvas::blend(int x, int y, uint8_t g, int alpha) {
    if (x < 0 || y < 0 || x >= w_ || y >= h_ || alpha <= 0) return;
    uint8_t& dst = data_[static_cast<size_t>(y) * w_ + x];
    if (alpha >= 255) {
        dst = g;
        return;
    }
    dst = static_cast<uint8_t>((g * alpha + dst * (255 - alpha) + 127) / 255);
}

void Canvas::fill(const Rect& r, uint8_t g) {
    const Rect c = r.clipTo(bounds());
    for (int y = c.y; y < c.bottom(); ++y) {
        uint8_t* p = row(y) + c.x;
        std::fill(p, p + c.w, g);
    }
}

void Canvas::frame(const Rect& r, uint8_t g, int t) {
    if (r.empty() || t <= 0) return;
    fill({r.x, r.y, r.w, t}, g);
    fill({r.x, r.bottom() - t, r.w, t}, g);
    fill({r.x, r.y, t, r.h}, g);
    fill({r.right() - t, r.y, t, r.h}, g);
}

void Canvas::hline(int x0, int x1, int y, uint8_t g, int t) {
    if (x1 < x0) std::swap(x0, x1);
    fill({x0, y - t / 2, x1 - x0 + 1, t}, g);
}

void Canvas::vline(int x, int y0, int y1, uint8_t g, int t) {
    if (y1 < y0) std::swap(y0, y1);
    fill({x - t / 2, y0, t, y1 - y0 + 1}, g);
}

void Canvas::blitRotated(const Canvas& src, const Rect& dst, Rot r) {
    const int sw = src.width(), sh = src.height();
    for (int v = 0; v < sh; ++v) {
        const uint8_t* srow = src.row(v);
        for (int u = 0; u < sw; ++u) {
            int x = 0, y = 0;
            readerToScreen(r, dst, u, v, x, y);
            set(x, y, srow[u]);
        }
    }
}

// ---------------------------------------------------------------------------
// Text
// ---------------------------------------------------------------------------

bool glyphSupported(char c) { return findGlyph(c) != nullptr; }

float capHeight(float emPx) { return kCapHeight * emPx; }

int textWidth(const std::string& text, float emPx, float tracking) {
    if (text.empty()) return 0;
    const float adv = kAdvance * emPx + tracking * emPx;
    return static_cast<int>(text.size() * adv - tracking * emPx + 0.5f);
}

int drawText(Canvas& c, const std::string& text, int x, int y, float emPx, uint8_t color,
             float tracking) {
    const float adv = (kAdvance + tracking) * emPx;
    float pen = static_cast<float>(x);

    for (char ch : text) {
        const Raster* r = rasterise(ch, emPx);
        if (r && r->w > 0) {
            const int gx = static_cast<int>(pen + 0.5f) + r->offX;
            const int gy = y + r->offY;
            for (int py = 0; py < r->h; ++py) {
                const uint8_t* arow = r->alpha.data() + static_cast<size_t>(py) * r->w;
                for (int px = 0; px < r->w; ++px) {
                    if (arow[px]) c.blend(gx + px, gy + py, color, arow[px]);
                }
            }
        }
        pen += adv;
    }
    return textWidth(text, emPx, tracking);
}

void drawTextCentered(Canvas& c, const std::string& text, const Rect& box, float emPx,
                      uint8_t color, float tracking) {
    const int w = textWidth(text, emPx, tracking);
    const int x = box.x + (box.w - w) / 2;
    const int y = box.y + static_cast<int>((box.h - capHeight(emPx)) / 2.0f + 0.5f);
    drawText(c, text, x, y, emPx, color, tracking);
}

float fitEm(const std::string& text, const Rect& box, float pad, float tracking) {
    if (text.empty()) return 0.0f;
    const float availW = static_cast<float>(box.w) - 2.0f * pad;
    const float availH = static_cast<float>(box.h) - 2.0f * pad;
    if (availW <= 0.0f || availH <= 0.0f) return 0.0f;

    // Strokes are centred on the skeleton, so ink spills half a stroke beyond
    // the nominal advance box on every side. Budget for it, or glyphs clip.
    const float bleed = 2.0f * kHalfStroke;
    const float widthPerEm =
        static_cast<float>(text.size()) * (kAdvance + tracking) - tracking + bleed;
    const float heightPerEm = kCapHeight + bleed;

    const float byWidth = widthPerEm > 0.0f ? availW / widthPerEm : availH;
    const float byHeight = availH / heightPerEm;
    return std::min(byWidth, byHeight);
}

}  // namespace gfx
