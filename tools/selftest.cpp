// selftest.cpp — checks the parts that are easy to get subtly wrong:
// rotation round-trips, per-seat hit testing, hold accumulation, undo,
// and the persistence format.
#include "../src/app.hpp"

#include <cstdio>
#include <string>

static int failures = 0;

static void check(bool ok, const std::string& what) {
    if (!ok) {
        std::printf("FAIL  %s\n", what.c_str());
        ++failures;
    }
}

// Every reader-frame point must survive a trip to screen space and back.
static void testRotationRoundTrip() {
    const gfx::Rect panels[] = {{0, 0, 290, 366}, {310, 434, 290, 366}, {0, 270, 250, 260}};
    const gfx::Rot rots[] = {gfx::Rot::R0, gfx::Rot::R90, gfx::Rot::R180, gfx::Rot::R270};

    for (const auto& p : panels) {
        for (gfx::Rot r : rots) {
            const int W = gfx::readerW(r, p.w, p.h);
            const int H = gfx::readerH(r, p.w, p.h);
            for (int v = 0; v < H; v += 7) {
                for (int u = 0; u < W; u += 7) {
                    int x = 0, y = 0, u2 = 0, v2 = 0;
                    gfx::readerToScreen(r, p, u, v, x, y);
                    check(p.contains(x, y), "rotated point stays inside the panel");
                    gfx::screenToReader(r, p, x, y, u2, v2);
                    check(u2 == u && v2 == v, "reader->screen->reader round trip");
                }
            }
        }
    }
}

// Tapping the left half of a panel must lower that seat's life and no other,
// whichever way the panel faces.
static void testPerSeatHitTesting() {
    for (int n : {2, 3, 4, 5}) {
        const auto panels = app::seatLayout(n);
        check(static_cast<int>(panels.size()) == n, "seat count matches layout");

        for (int i = 0; i < n; ++i) {
            const auto& p = panels[i];
            const int W = gfx::readerW(p.rot, p.rect.w, p.rect.h);
            const int H = gfx::readerH(p.rot, p.rect.w, p.rect.h);

            for (int half = 0; half < 2; ++half) {
                app::App a;
                a.setPlayerCount(n);
                a.newGame();

                int x = 0, y = 0;
                gfx::readerToScreen(p.rot, p.rect, half == 0 ? W / 4 : W * 3 / 4, H / 2, x, y);
                a.onPressDown(x, y, 1000);
                a.onRelease(1050);

                const int expect = app::kStartLife + (half == 0 ? -1 : 1);
                const std::string where =
                    std::to_string(n) + "P seat " + std::to_string(i + 1) +
                    (half == 0 ? " minus half" : " plus half");
                check(a.life(i) == expect, where + " changes its own life");

                for (int j = 0; j < n; ++j) {
                    if (j == i) continue;
                    check(a.life(j) == app::kStartLife, where + " leaves seat " + std::to_string(j + 1));
                }
            }
        }
    }
}

// Panels must not overlap, or a tap near a seam would be ambiguous.
static void testPanelsDoNotOverlap() {
    for (int n : {2, 3, 4, 5}) {
        const auto panels = app::seatLayout(n);
        for (size_t i = 0; i < panels.size(); ++i) {
            check(panels[i].rect.x >= 0 && panels[i].rect.y >= 0 &&
                      panels[i].rect.right() <= app::kScreenW &&
                      panels[i].rect.bottom() <= app::kScreenH,
                  std::to_string(n) + "P panel on screen");
            for (size_t j = i + 1; j < panels.size(); ++j) {
                const gfx::Rect c = panels[i].rect.clipTo(panels[j].rect);
                check(c.empty(), std::to_string(n) + "P panels disjoint");
            }
        }
    }
}

// The hub must win over whatever panel it sits on, in every layout.
static void testHubAlwaysReachable() {
    for (int n : {2, 3, 4, 5}) {
        app::App a;
        a.setPlayerCount(n);
        a.newGame();
        a.onPressDown(300, 400, 1000);
        check(a.menuOpen(), std::to_string(n) + "P hub opens the menu");
    }
}

static void testHoldAccumulatesThenCommits() {
    app::App a;
    a.setPlayerCount(4);
    a.newGame();

    const auto panels = app::seatLayout(4);
    const auto& p = panels[0];
    const int W = gfx::readerW(p.rot, p.rect.w, p.rect.h);
    const int H = gfx::readerH(p.rot, p.rect.w, p.rect.h);
    int x = 0, y = 0;
    gfx::readerToScreen(p.rot, p.rect, W / 4, H / 2, x, y);

    int64_t t = 1000;
    a.onPressDown(x, y, t);
    check(a.life(0) == app::kStartLife - 1, "press applies one immediately");

    t += app::kHoldDelayMs + 5;
    a.onTimer(t);
    check(a.life(0) == app::kStartLife - 1 - app::kHoldStep, "hold applies its first step");

    t += app::kHoldRepeatMs + 5;
    a.onTimer(t);
    check(a.life(0) == app::kStartLife - 1 - 2 * app::kHoldStep, "hold repeats");

    a.onRelease(t + 10);
    const int afterHold = a.life(0);

    // A tap after the badge expires starts a fresh burst, so undo should take
    // back only that tap.
    t += app::kBadgeLingerMs + 50;
    a.onTimer(t);
    a.onPressDown(x, y, t);
    a.onRelease(t + 40);
    check(a.life(0) == afterHold - 1, "new burst applies one");
}

static void testUndoRestoresTheWholeBurst() {
    app::App a;
    a.setPlayerCount(2);
    a.newGame();

    const auto panels = app::seatLayout(2);
    const auto& p = panels[1];  // the rotated seat, to exercise both paths
    const int W = gfx::readerW(p.rot, p.rect.w, p.rect.h);
    const int H = gfx::readerH(p.rot, p.rect.w, p.rect.h);
    int x = 0, y = 0;
    gfx::readerToScreen(p.rot, p.rect, W / 4, H / 2, x, y);

    int64_t t = 1000;
    for (int k = 0; k < 3; ++k) {
        a.onPressDown(x, y, t);
        a.onRelease(t + 40);
        t += 100;
    }
    check(a.life(1) == app::kStartLife - 3, "three taps in one burst");

    a.openMenu();
    a.onPressDown(161, 545, t);  // centre of UNDO
    check(a.life(1) == app::kStartLife, "undo rewinds the whole burst");
    check(!a.menuOpen(), "undo closes the menu");

    // BACK must leave the game alone.
    app::App b;
    b.setPlayerCount(2);
    b.newGame();
    b.onPressDown(x, y, t);
    b.onRelease(t + 40);
    b.openMenu();
    b.onPressDown(439, 545, t);  // centre of BACK
    check(b.life(1) == app::kStartLife - 1 && !b.menuOpen(),
          "back closes without changing life");
}

static void testPersistenceRoundTrip() {
    app::App a;
    a.setPlayerCount(5);
    a.newGame();

    const auto panels = app::seatLayout(5);
    int64_t t = 1000;
    for (int i = 0; i < 5; ++i) {
        const auto& p = panels[i];
        const int W = gfx::readerW(p.rot, p.rect.w, p.rect.h);
        const int H = gfx::readerH(p.rot, p.rect.w, p.rect.h);
        int x = 0, y = 0;
        gfx::readerToScreen(p.rot, p.rect, W / 4, H / 2, x, y);
        for (int k = 0; k <= i; ++k) {
            a.onPressDown(x, y, t);
            a.onRelease(t + 40);
            t += 100;
        }
    }

    const std::string blob = a.serialise();
    app::App b;
    check(b.deserialise(blob), "state parses");
    check(b.playerCount() == 5, "player count survives");
    for (int i = 0; i < 5; ++i) check(b.life(i) == a.life(i), "life survives");

    app::App c;
    check(!c.deserialise("garbage\nnot a save file\n"), "junk is rejected");
}

int main() {
    testRotationRoundTrip();
    testPanelsDoNotOverlap();
    testPerSeatHitTesting();
    testHubAlwaysReachable();
    testHoldAccumulatesThenCommits();
    testUndoRestoresTheWholeBurst();
    testPersistenceRoundTrip();

    if (failures == 0) {
        std::printf("all checks passed\n");
        return 0;
    }
    std::printf("%d check(s) failed\n", failures);
    return 1;
}
