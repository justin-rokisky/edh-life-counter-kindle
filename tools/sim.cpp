// sim.cpp — renders the UI on the host so layouts can be checked without a
// Kindle. Drives the same App code the device build uses.
#include "../src/app.hpp"

#include <cstdio>
#include <string>
#include <vector>

static void writePGM(const std::string& path, const gfx::Canvas& c) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) {
        std::fprintf(stderr, "cannot write %s\n", path.c_str());
        return;
    }
    std::fprintf(f, "P5\n%d %d\n255\n", c.width(), c.height());
    for (int y = 0; y < c.height(); ++y) std::fwrite(c.row(y), 1, c.width(), f);
    std::fclose(f);
}

// Tap at a screen point: press, then release a moment later.
static void tap(app::App& a, int x, int y, int64_t& t) {
    a.onPressDown(x, y, t);
    t += 90;
    a.onRelease(t);
    t += 120;
}

int main(int argc, char** argv) {
    const std::string outDir = argc > 1 ? argv[1] : "out";
    int64_t t = 1000;

    // One sheet per player count, with lives nudged so the digits differ.
    const int counts[] = {2, 3, 4, 5};
    for (int n : counts) {
        app::App a;
        a.setPlayerCount(n);
        a.newGame();

        // Walk some damage in so no two panels show the same number.
        const auto panels = app::seatLayout(n);
        for (int i = 0; i < n; ++i) {
            const auto& p = panels[i];
            int x, y;
            // A point in the left half of the panel's reader frame = minus.
            const int W = gfx::readerW(p.rot, p.rect.w, p.rect.h);
            const int H = gfx::readerH(p.rot, p.rect.w, p.rect.h);
            gfx::readerToScreen(p.rot, p.rect, W / 4, H / 2, x, y);
            for (int k = 0; k < i + 1; ++k) tap(a, x, y, t);
        }
        // Leave a badge visible on the last player touched.
        writePGM(outDir + "/layout" + std::to_string(n) + ".pgm", a.screen());
    }

    // Menu sheet.
    {
        app::App a;
        a.setPlayerCount(4);
        a.newGame();
        a.openMenu();
        writePGM(outDir + "/menu.pgm", a.screen());
    }

    // Three-digit and negative stress test on the tightest layout.
    {
        app::App a;
        a.setPlayerCount(5);
        a.newGame();
        const auto panels = app::seatLayout(5);
        // Drive player 2 deep negative and player 4 past 100 using holds.
        auto hold = [&](int idx, bool plus, int steps) {
            const auto& p = panels[idx];
            const int W = gfx::readerW(p.rot, p.rect.w, p.rect.h);
            const int H = gfx::readerH(p.rot, p.rect.w, p.rect.h);
            int x, y;
            gfx::readerToScreen(p.rot, p.rect, plus ? W * 3 / 4 : W / 4, H / 2, x, y);
            a.onPressDown(x, y, t);
            for (int k = 0; k < steps; ++k) {
                t += app::kHoldRepeatMs + 10;
                a.onTimer(t);
            }
            t += 50;
            a.onRelease(t);
            t += 100;
        };
        hold(1, false, 11);  // 40 - 1 - 55 = -16
        hold(3, true, 14);   // 40 + 1 + 70 = 111
        writePGM(outDir + "/stress.pgm", a.screen());
    }

    std::printf("ok\n");
    return 0;
}
