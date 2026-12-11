#include "app.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace app {
namespace {

using gfx::Canvas;
using gfx::Rect;
using gfx::Rot;

constexpr uint8_t kWhite = 255;
constexpr uint8_t kBlack = 0;
constexpr uint8_t kRule = 150;   // panel borders
constexpr uint8_t kFaint = 185;  // +/- hints

// Rounded-rectangle fill. Corner pixels outside the radius are left alone,
// which is enough at these sizes and keeps the look deliberate.
void roundRect(Canvas& c, const Rect& r, int radius, uint8_t color) {
    if (r.empty()) return;
    c.fill(r, color);
    if (radius <= 0) return;
    const float rad = static_cast<float>(radius);
    for (int cy = 0; cy < radius; ++cy) {
        for (int cx = 0; cx < radius; ++cx) {
            const float dx = rad - 0.5f - static_cast<float>(cx);
            const float dy = rad - 0.5f - static_cast<float>(cy);
            if (std::sqrt(dx * dx + dy * dy) <= rad) continue;
            c.set(r.x + cx, r.y + cy, kWhite);
            c.set(r.right() - 1 - cx, r.y + cy, kWhite);
            c.set(r.x + cx, r.bottom() - 1 - cy, kWhite);
            c.set(r.right() - 1 - cx, r.bottom() - 1 - cy, kWhite);
        }
    }
}

void roundFrame(Canvas& c, const Rect& r, int radius, int thickness, uint8_t color) {
    roundRect(c, r, radius, color);
    roundRect(c, r.inset(thickness), std::max(0, radius - thickness), kWhite);
}

// Boxes inside a panel's reader frame.
struct PanelBoxes {
    Rect number;
    Rect badge;
    Rect tag;
    Rect minusHint;
    Rect plusHint;
};

PanelBoxes panelBoxes(int W, int H) {
    PanelBoxes b;
    const int topStrip = 50;
    const int bottomStrip = 46;
    b.tag = {14, 10, 84, 30};
    b.badge = {W / 2, 6, W / 2 - 14, 36};
    b.number = {14, topStrip, W - 28, H - topStrip - bottomStrip};
    b.minusHint = {14, H - bottomStrip + 8, 52, 28};
    b.plusHint = {W - 14 - 52, H - bottomStrip + 8, 52, 28};
    return b;
}

// Digits sized to exactly fill their box look cramped and leave no room for
// the badge. Back off a little.
constexpr float kDigitComfort = 0.92f;

std::string deltaText(int d) {
    if (d == 0) return "";
    std::string s = d > 0 ? "+" : "-";
    s += std::to_string(d > 0 ? d : -d);
    return s;
}

}  // namespace

// ---------------------------------------------------------------------------
// Seat layouts. Index 0 is always the bottom seat; the rest run anticlockwise
// around the table so that adding a player never reshuffles the existing ones
// more than necessary.
// ---------------------------------------------------------------------------

std::vector<Panel> seatLayout(int n) {
    switch (n) {
        case 2:
            return {
                {{0, 434, 600, 366}, Rot::R0},
                {{0, 0, 600, 366}, Rot::R180},
            };
        case 3:
            return {
                {{0, 434, 600, 366}, Rot::R0},
                {{0, 0, 290, 366}, Rot::R180},
                {{310, 0, 290, 366}, Rot::R180},
            };
        case 5:
            return {
                {{0, 550, 600, 250}, Rot::R0},
                {{0, 270, 250, 260}, Rot::R270},
                {{0, 0, 290, 250}, Rot::R180},
                {{310, 0, 290, 250}, Rot::R180},
                {{350, 270, 250, 260}, Rot::R90},
            };
        case 4:
        default:
            return {
                {{0, 434, 290, 366}, Rot::R0},
                {{0, 0, 290, 366}, Rot::R180},
                {{310, 0, 290, 366}, Rot::R180},
                {{310, 434, 290, 366}, Rot::R0},
            };
    }
}

// ---------------------------------------------------------------------------
// App
// ---------------------------------------------------------------------------

App::App() : screen_(kScreenW, kScreenH, kWhite) {
    panels_ = seatLayout(playerCount_);
    for (auto& p : players_) p.life = kStartLife;
    partialsSinceFlash_.fill(0);
}

void App::start() { paintAll(Refresh::Flash); }

std::vector<DirtyRegion> App::takeDirty() {
    std::vector<DirtyRegion> out;
    out.swap(dirty_);
    return out;
}

void App::markDirty(const Rect& r, Refresh refresh) {
    const Rect clipped = r.clipTo(screen_.bounds());
    if (clipped.empty()) return;
    // Merge into an existing region when they overlap, so one touch does not
    // turn into three separate e-ink updates.
    for (auto& d : dirty_) {
        const Rect u = d.rect.unite(clipped);
        const long areaSum = static_cast<long>(d.rect.w) * d.rect.h +
                             static_cast<long>(clipped.w) * clipped.h;
        if (static_cast<long>(u.w) * u.h <= areaSum * 3 / 2) {
            d.rect = u;
            if (refresh == Refresh::Flash) d.refresh = Refresh::Flash;
            return;
        }
    }
    dirty_.push_back({clipped, refresh});
}

// --- geometry helpers ------------------------------------------------------

Rect App::readerRectToScreen(int i, const Rect& r) const {
    const Panel& p = panels_[i];
    int xs[4], ys[4];
    const int us[4] = {r.x, r.right() - 1, r.x, r.right() - 1};
    const int vs[4] = {r.y, r.y, r.bottom() - 1, r.bottom() - 1};
    for (int k = 0; k < 4; ++k) gfx::readerToScreen(p.rot, p.rect, us[k], vs[k], xs[k], ys[k]);
    const int x0 = *std::min_element(xs, xs + 4);
    const int x1 = *std::max_element(xs, xs + 4);
    const int y0 = *std::min_element(ys, ys + 4);
    const int y1 = *std::max_element(ys, ys + 4);
    return {x0, y0, x1 - x0 + 1, y1 - y0 + 1};
}

// --- hit testing -----------------------------------------------------------

Rect App::menuItemRect(MenuItem it) const {
    switch (it) {
        case MenuItem::Players2: return {30, 112, 123, 130};
        case MenuItem::Players3: return {169, 112, 123, 130};
        case MenuItem::Players4: return {308, 112, 123, 130};
        case MenuItem::Players5: return {447, 112, 123, 130};
        case MenuItem::NewGame: return {30, 300, 540, 150};
        case MenuItem::Undo: return {30, 490, 262, 110};
        case MenuItem::Back: return {308, 490, 262, 110};
        case MenuItem::Exit: return {170, 640, 260, 95};
        default: return {};
    }
}

Hit App::hitTest(int x, int y) const {
    if (menuOpen_) {
        for (int i = 0; i < static_cast<int>(MenuItem::Count); ++i) {
            if (menuItemRect(static_cast<MenuItem>(i)).contains(x, y))
                return {HitKind::Menu, i};
        }
        return {};
    }

    if (hub_.contains(x, y)) return {HitKind::Hub, -1};

    for (int i = 0; i < playerCount_; ++i) {
        const Panel& p = panels_[i];
        if (!p.rect.contains(x, y)) continue;

        int u, v;
        gfx::screenToReader(p.rot, p.rect, x, y, u, v);
        const int W = gfx::readerW(p.rot, p.rect.w, p.rect.h);
        const int H = gfx::readerH(p.rot, p.rect.w, p.rect.h);

        // Dead margin: an IR touch frame picks up card edges and sleeves that
        // graze the bezel, so ignore anything close to the panel border.
        constexpr int kMargin = 8;
        if (u < kMargin || u >= W - kMargin || v < kMargin || v >= H - kMargin) return {};

        return {u < W / 2 ? HitKind::Minus : HitKind::Plus, i};
    }
    return {};
}

// --- model -----------------------------------------------------------------

void App::pushUndo() {
    std::array<int, kMaxPlayers> snap{};
    for (int i = 0; i < kMaxPlayers; ++i) snap[i] = players_[i].life;
    undoStack_.push_back(snap);
    if (undoStack_.size() > 32) undoStack_.erase(undoStack_.begin());
}

void App::undo() {
    if (undoStack_.empty()) return;
    const auto snap = undoStack_.back();
    undoStack_.pop_back();
    for (int i = 0; i < kMaxPlayers; ++i) {
        players_[i].life = snap[i];
        players_[i].runDelta = 0;
    }
    badgeActive_ = false;
}

void App::applyDelta(int player, int delta, int64_t nowMs) {
    if (player < 0 || player >= playerCount_) return;
    if (!badgeActive_) pushUndo();  // one undo entry per burst, not per tap

    players_[player].life += delta;
    players_[player].runDelta += delta;
    lastInputMs_ = nowMs;
    badgeActive_ = true;
}

void App::clearBadges(bool repaint) {
    for (int i = 0; i < playerCount_; ++i) {
        if (players_[i].runDelta == 0) continue;
        players_[i].runDelta = 0;
        if (repaint) paintPanel(i, false, true);
    }
    badgeActive_ = false;
}

void App::setPlayerCount(int n) {
    playerCount_ = std::clamp(n, kMinPlayers, kMaxPlayers);
    panels_ = seatLayout(playerCount_);
}

void App::newGame() {
    for (auto& p : players_) {
        p.life = kStartLife;
        p.runDelta = 0;
    }
    undoStack_.clear();
    badgeActive_ = false;
    partialsSinceFlash_.fill(0);
    menuOpen_ = false;
    paintAll(Refresh::Flash);
}

void App::openMenu() {
    clearBadges(false);
    menuOpen_ = true;
    paintMenu();
}

void App::closeMenu() {
    menuOpen_ = false;
    partialsSinceFlash_.fill(0);
    paintAll(Refresh::Flash);
}

// --- input -----------------------------------------------------------------

void App::onPressDown(int x, int y, int64_t nowMs) {
    const Hit h = hitTest(x, y);
    pressing_ = true;
    pressHit_ = h;
    pressStartMs_ = nowMs;
    lastHoldStepMs_ = nowMs;
    pressBecameHold_ = false;
    holdDigitsPending_ = false;

    switch (h.kind) {
        case HitKind::Hub:
            openMenu();
            pressing_ = false;
            return;

        case HitKind::Minus:
        case HitKind::Plus: {
            const int d = (h.kind == HitKind::Plus) ? 1 : -1;
            applyDelta(h.index, d, nowMs);
            paintPanel(h.index, true, true);
            return;
        }

        case HitKind::Menu: {
            pressing_ = false;
            const auto item = static_cast<MenuItem>(h.index);
            switch (item) {
                case MenuItem::Players2: setPlayerCount(2); paintMenu(); break;
                case MenuItem::Players3: setPlayerCount(3); paintMenu(); break;
                case MenuItem::Players4: setPlayerCount(4); paintMenu(); break;
                case MenuItem::Players5: setPlayerCount(5); paintMenu(); break;
                case MenuItem::NewGame: newGame(); break;
                case MenuItem::Undo: undo(); closeMenu(); break;
                case MenuItem::Back: closeMenu(); break;
                case MenuItem::Exit: exit_ = true; break;
                default: break;
            }
            return;
        }

        case HitKind::None:
        default:
            pressing_ = false;
            return;
    }
}

void App::onHoldStep(int64_t nowMs) {
    if (!pressing_) return;
    if (pressHit_.kind != HitKind::Minus && pressHit_.kind != HitKind::Plus) return;

    pressBecameHold_ = true;
    lastHoldStepMs_ = nowMs;

    const int d = (pressHit_.kind == HitKind::Plus) ? kHoldStep : -kHoldStep;
    applyDelta(pressHit_.index, d, nowMs);

    // Only the badge is repainted while the finger is down. Redrawing the big
    // digits at every step would queue several hundred milliseconds of e-ink
    // updates behind each other and smear.
    paintPanel(pressHit_.index, false, true);
    holdDigitsPending_ = true;
}

void App::onRelease(int64_t nowMs) {
    if (pressing_ && holdDigitsPending_ && pressHit_.index >= 0) {
        paintPanel(pressHit_.index, true, true);
    }
    (void)nowMs;
    pressing_ = false;
    pressBecameHold_ = false;
    holdDigitsPending_ = false;
}

void App::onTimer(int64_t nowMs) {
    if (pressing_ && (pressHit_.kind == HitKind::Minus || pressHit_.kind == HitKind::Plus)) {
        const int64_t due = pressBecameHold_ ? lastHoldStepMs_ + kHoldRepeatMs
                                             : pressStartMs_ + kHoldDelayMs;
        if (nowMs >= due) {
            onHoldStep(nowMs);
            return;
        }
    }
    if (badgeActive_ && nowMs >= lastInputMs_ + kBadgeLingerMs) clearBadges(true);
}

int64_t App::nextDeadline() const {
    if (pressing_ && (pressHit_.kind == HitKind::Minus || pressHit_.kind == HitKind::Plus)) {
        return pressBecameHold_ ? lastHoldStepMs_ + kHoldRepeatMs : pressStartMs_ + kHoldDelayMs;
    }
    if (badgeActive_) return lastInputMs_ + kBadgeLingerMs;
    return 0;
}

// --- rendering -------------------------------------------------------------

void App::renderPanelInto(Canvas& dst, int i) const {
    const Panel& p = panels_[i];
    const int W = gfx::readerW(p.rot, p.rect.w, p.rect.h);
    const int H = gfx::readerH(p.rot, p.rect.w, p.rect.h);
    const PanelBoxes b = panelBoxes(W, H);

    dst.reset(W, H, kWhite);
    roundFrame(dst, {3, 3, W - 6, H - 6}, 14, 2, kRule);

    // Seat label.
    gfx::drawText(dst, "P" + std::to_string(i + 1), b.tag.x, b.tag.y, 30.0f, kRule, 0.02f);

    // Running change for this burst.
    const std::string badge = deltaText(players_[i].runDelta);
    if (!badge.empty()) {
        const float em = 40.0f;
        const int w = gfx::textWidth(badge, em, 0.02f);
        gfx::drawText(dst, badge, b.badge.right() - w, b.badge.y, em, kBlack, 0.02f);
    }

    // The life total.
    const std::string life = std::to_string(players_[i].life);
    const float em = gfx::fitEm(life, b.number, 4.0f, 0.02f) * kDigitComfort;
    gfx::drawTextCentered(dst, life, b.number, em, kBlack, 0.02f);

    // Which half does what.
    gfx::drawTextCentered(dst, "-", b.minusHint, 34.0f, kFaint, 0.02f);
    gfx::drawTextCentered(dst, "+", b.plusHint, 34.0f, kFaint, 0.02f);
}

void App::paintPanel(int i, bool digitsChanged, bool badgeChanged) {
    if (i < 0 || i >= playerCount_) return;

    Canvas panel;
    renderPanelInto(panel, i);
    screen_.blitRotated(panel, panels_[i].rect, panels_[i].rot);

    const int W = panel.width(), H = panel.height();
    const PanelBoxes b = panelBoxes(W, H);

    Rect changed{};
    if (digitsChanged) changed = changed.unite(readerRectToScreen(i, b.number));
    if (badgeChanged) changed = changed.unite(readerRectToScreen(i, b.badge));
    if (changed.empty()) return;

    // Periodically spend one flashing refresh to clear accumulated ghosting.
    Refresh mode = Refresh::Partial;
    if (digitsChanged) {
        if (++partialsSinceFlash_[i] >= kPartialsBeforeFlash) {
            partialsSinceFlash_[i] = 0;
            mode = Refresh::Flash;
            changed = panels_[i].rect;
        }
    }
    markDirty(changed, mode);
}

void App::paintHub() {
    screen_.fill(hub_, kWhite);
    roundRect(screen_, hub_, 14, kBlack);
    const int bw = 30, bh = 4;
    const int bx = hub_.x + (hub_.w - bw) / 2;
    for (int k = 0; k < 3; ++k) {
        screen_.fill({bx, hub_.y + 20 + k * 10, bw, bh}, kWhite);
    }
}

// --- battery gauge -----------------------------------------------------------
//
// Lives in empty table space next to the hub: right of it in the 2-4 player
// layouts (the strip between the top and bottom rows), below it in the 5
// player layout (the column between the side seats). Never overlaps a panel,
// so it needs no hit testing and no panel ever paints over it.

inline constexpr int kBatteryLow = 15;

Rect App::batteryRect() const {
    if (panels_.size() == 5) return {hub_.x - 14, hub_.bottom() + 10, hub_.w + 28, 72};
    return {hub_.right() + 12, hub_.y, 104, hub_.h};
}

void App::setBattery(int percent) {
    if (percent > 100) percent = 100;
    if (percent < -1) percent = -1;
    if (percent == battery_) return;
    battery_ = percent;
    if (menuOpen_) return;  // the menu covers it; paintAll redraws on close
    paintBattery();
    markDirty(batteryRect(), Refresh::Partial);
}

void App::paintBattery() {
    const Rect box = batteryRect();
    screen_.fill(box, kWhite);
    if (battery_ < 0) return;

    const bool low = battery_ <= kBatteryLow;
    const uint8_t fg = low ? kWhite : kBlack;
    const uint8_t bg = low ? kBlack : kWhite;
    if (low) roundRect(screen_, box, 12, bg);

    // Body and terminal nub, with a fill bar proportional to charge.
    const int bodyW = 46, bodyH = 22, nubW = 5, nubH = 10;
    const Rect body{box.x + (box.w - bodyW - nubW) / 2, box.y + 8, bodyW, bodyH};
    // Outline by hand: roundFrame always clears its interior to white.
    roundRect(screen_, body, 4, fg);
    roundRect(screen_, body.inset(3), 1, bg);
    screen_.fill({body.right(), body.y + (bodyH - nubH) / 2, nubW, nubH}, fg);
    const Rect inner = body.inset(5);
    int fillW = inner.w * battery_ / 100;
    if (battery_ > 0 && fillW < 2) fillW = 2;
    screen_.fill({inner.x, inner.y, fillW, inner.h}, fg);

    const Rect textBox{box.x, body.bottom() + 4, box.w, box.bottom() - body.bottom() - 8};
    gfx::drawTextCentered(screen_, std::to_string(battery_), textBox, 26.0f, fg, 0.04f);
}

void App::paintAll(Refresh r) {
    screen_.fillAll(kWhite);
    Canvas panel;
    for (int i = 0; i < playerCount_; ++i) {
        renderPanelInto(panel, i);
        screen_.blitRotated(panel, panels_[i].rect, panels_[i].rot);
    }
    paintHub();
    paintBattery();
    dirty_.clear();
    markDirty(screen_.bounds(), r);
}

void App::paintMenu() {
    screen_.fillAll(kWhite);

    struct Btn {
        MenuItem id;
        const char* label;
        bool selected;
    };
    const Btn buttons[] = {
        {MenuItem::Players2, "2", playerCount_ == 2},
        {MenuItem::Players3, "3", playerCount_ == 3},
        {MenuItem::Players4, "4", playerCount_ == 4},
        {MenuItem::Players5, "5", playerCount_ == 5},
        {MenuItem::NewGame, "NEW GAME", false},
        {MenuItem::Undo, "UNDO", false},
        {MenuItem::Back, "BACK", false},
        {MenuItem::Exit, "EXIT", false},
    };

    gfx::drawText(screen_, "PLAYERS", 30, 54, 32.0f, kRule, 0.08f);
    gfx::drawText(screen_, "NEW GAME STARTS EVERYONE AT 40", 30, 262, 22.0f, kRule, 0.05f);

    for (const Btn& b : buttons) {
        const Rect r = menuItemRect(b.id);
        if (r.empty()) continue;

        const bool emphatic = (b.id == MenuItem::NewGame);
        const bool filled = b.selected || emphatic;
        if (filled) {
            roundRect(screen_, r, 16, kBlack);
        } else {
            roundFrame(screen_, r, 16, 3, kBlack);
        }

        const std::string label = b.label;
        const float em = std::min(gfx::fitEm(label, r, 22.0f, 0.04f), 62.0f);
        gfx::drawTextCentered(screen_, label, r, em, filled ? kWhite : kBlack, 0.04f);
    }

    dirty_.clear();
    markDirty(screen_.bounds(), Refresh::Flash);
}

// --- persistence -----------------------------------------------------------

std::string App::serialise() const {
    std::ostringstream os;
    os << "v 1\n";
    os << "players " << playerCount_ << "\n";
    os << "start " << kStartLife << "\n";
    os << "life";
    for (int i = 0; i < kMaxPlayers; ++i) os << ' ' << players_[i].life;
    os << "\n";
    return os.str();
}

bool App::deserialise(const std::string& text) {
    std::istringstream is(text);
    std::string key;
    int version = 0, players = playerCount_, start = kStartLife;
    std::array<int, kMaxPlayers> lives{};
    lives.fill(start);
    bool sawLife = false;

    while (is >> key) {
        if (key == "v") {
            is >> version;
        } else if (key == "players") {
            is >> players;
        } else if (key == "start") {
            is >> start;
        } else if (key == "life") {
            for (int i = 0; i < kMaxPlayers; ++i) is >> lives[i];
            sawLife = true;
        } else {
            std::string rest;
            std::getline(is, rest);
        }
    }
    if (version != 1 || !sawLife) return false;

    setPlayerCount(players);
    for (int i = 0; i < kMaxPlayers; ++i) {
        players_[i].life = std::clamp(lives[i], -99, 999);
        players_[i].runDelta = 0;
    }
    badgeActive_ = false;
    undoStack_.clear();
    return true;
}

}  // namespace app
