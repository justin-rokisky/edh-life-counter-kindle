// app.hpp — seat layouts, the life model, and all rendering.
//
// This layer knows nothing about framebuffers or evdev. It owns a 600x800
// canvas, accepts abstract input events, and reports which rectangles changed
// so the device layer can refresh as little of the screen as possible.
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "gfx.hpp"

namespace app {

inline constexpr int kScreenW = 600;
inline constexpr int kScreenH = 800;

inline constexpr int kMinPlayers = 2;
inline constexpr int kMaxPlayers = 5;

// Commander starts at 40. There is no other option.
inline constexpr int kStartLife = 40;

// Timings, milliseconds.
inline constexpr int64_t kHoldDelayMs = 450;   // press longer than this becomes a hold
inline constexpr int64_t kHoldRepeatMs = 320;  // step interval while holding
inline constexpr int64_t kBadgeLingerMs = 3000;
inline constexpr int kHoldStep = 5;

// Refresh how-to for a dirty region.
enum class Refresh : uint8_t {
    Partial,  // fast, non-flashing; may leave faint ghosting
    Flash,    // slow, flashes; clears ghosting
};

struct DirtyRegion {
    gfx::Rect rect;
    Refresh refresh = Refresh::Partial;
};

// A seat: where its panel sits on screen and which way it faces.
struct Panel {
    gfx::Rect rect;
    gfx::Rot rot = gfx::Rot::R0;
};

// Panels for a given player count, ordered clockwise starting at the bottom.
std::vector<Panel> seatLayout(int playerCount);

// What the user touched.
enum class HitKind : uint8_t { None, Minus, Plus, Hub, Menu };

struct Hit {
    HitKind kind = HitKind::None;
    int index = -1;  // player index, or menu item id
};

enum class MenuItem : int {
    None = -1,
    Players2 = 0,
    Players3,
    Players4,
    Players5,
    NewGame,
    Undo,
    Back,
    Exit,
    Count,
};

class App {
  public:
    App();

    // --- lifecycle ---
    void start();  // first full paint
    bool wantsExit() const { return exit_; }

    // --- input, in screen coordinates ---
    void onPressDown(int x, int y, int64_t nowMs);
    void onHoldStep(int64_t nowMs);
    void onRelease(int64_t nowMs);
    void onTimer(int64_t nowMs);

    // Next moment the app wants waking, or 0 for "nothing pending".
    int64_t nextDeadline() const;

    // --- output ---
    const gfx::Canvas& screen() const { return screen_; }
    // Regions changed since the last call; clears the list.
    std::vector<DirtyRegion> takeDirty();

    // --- state, exposed for persistence and the simulator ---
    int playerCount() const { return playerCount_; }
    int life(int i) const { return players_[i].life; }
    bool menuOpen() const { return menuOpen_; }

    void setPlayerCount(int n);

    // Battery charge 0..100 for the gauge beside the hub; -1 hides it.
    // Repaints (and marks dirty) only when the value actually changes.
    void setBattery(int percent);
    int battery() const { return battery_; }
    gfx::Rect batteryRect() const;
    void newGame();
    void openMenu();
    void closeMenu();

    std::string serialise() const;
    bool deserialise(const std::string& text);

  private:
    struct Player {
        int life = kStartLife;
        int runDelta = 0;  // badge value for the current burst
    };

    // --- hit testing ---
    Hit hitTest(int x, int y) const;
    gfx::Rect menuItemRect(MenuItem it) const;

    // --- model ---
    void applyDelta(int player, int delta, int64_t nowMs);
    void pushUndo();
    void undo();
    void clearBadges(bool repaint);

    // --- rendering ---
    void paintAll(Refresh r);
    void paintPanel(int i, bool digitsChanged, bool badgeChanged);
    void paintHub();
    void paintBattery();
    void paintMenu();
    void renderPanelInto(gfx::Canvas& dst, int i) const;

    // Map a rect in a panel's reader frame to screen coordinates.
    gfx::Rect readerRectToScreen(int i, const gfx::Rect& r) const;
    void markDirty(const gfx::Rect& r, Refresh refresh);

    // --- state ---
    gfx::Canvas screen_;
    std::vector<DirtyRegion> dirty_;

    int playerCount_ = 4;
    std::array<Player, kMaxPlayers> players_{};
    std::vector<std::array<int, kMaxPlayers>> undoStack_;

    std::vector<Panel> panels_;
    gfx::Rect hub_{268, 368, 64, 64};
    int battery_ = -1;

    bool menuOpen_ = false;
    bool exit_ = false;

    // Current press.
    bool pressing_ = false;
    Hit pressHit_{};
    int64_t pressStartMs_ = 0;
    int64_t lastHoldStepMs_ = 0;
    bool pressBecameHold_ = false;
    bool holdDigitsPending_ = false;

    int64_t lastInputMs_ = 0;
    bool badgeActive_ = false;

    // Ghosting control: partial refreshes since each panel last flashed.
    std::array<int, kMaxPlayers> partialsSinceFlash_{};
    static constexpr int kPartialsBeforeFlash = 20;
};

}  // namespace app
