// Renders a specimen sheet of every glyph so the stroke font can be eyeballed.
#include "../src/gfx.hpp"

#include <cstdio>
#include <string>
#include <vector>

static void writePGM(const char* path, const gfx::Canvas& c) {
    FILE* f = std::fopen(path, "wb");
    std::fprintf(f, "P5\n%d %d\n255\n", c.width(), c.height());
    for (int y = 0; y < c.height(); ++y) std::fwrite(c.row(y), 1, c.width(), f);
    std::fclose(f);
}

int main() {
    gfx::Canvas c(900, 620, 255);

    const std::vector<std::string> rows = {"0123456789", "-+ 40 21 100", "NEW GAME",
                                           "RESET PLAYERS", "UNDO EXIT LIFE"};
    int y = 20;
    for (size_t i = 0; i < rows.size(); ++i) {
        const float em = (i == 0) ? 110.0f : 70.0f;
        gfx::drawText(c, rows[i], 18, y, em, 0, 0.02f);
        y += static_cast<int>(gfx::capHeight(em)) + 26;
    }

    // A size ramp, to check small sizes stay legible.
    int x = 18;
    for (float em : {18.0f, 24.0f, 32.0f, 48.0f, 64.0f}) {
        gfx::drawText(c, "40", x, y, em, 0, 0.02f);
        x += gfx::textWidth("40", em, 0.02f) + 24;
    }

    writePGM("out/fonttest.pgm", c);
    std::printf("ok\n");
    return 0;
}
