// The step that turns drawn pixels into tinted glass.
#include "../src/ui/glass.h"

#include <cstdio>

using namespace mdpp::ui;

int main() {
    int failures = 0;
    const auto check = [&](const char* name, bool good) {
        if (!good) ++failures, std::printf("FAIL %s\n", name);
    };
    const auto tint = [](std::uint32_t pixel, COLORREF under, int percent) {
        TintPixels(&pixel, 1, under, percent);
        return pixel;
    };
    const COLORREF dark = RGB(0x14, 0x18, 0x21), white = RGB(255, 255, 255);
    check("clear background vanishes", tint(0x141821, dark, 0) == 0);
    check("solid keeps the colour", tint(0x141821, dark, 100) == 0xFF141821);
    check("light mode is stained white", tint(0xFFFFFF, white, 60) == 0x99999999);
    check("text stays solid on clear glass", tint(0x000000, white, 0) == 0xFF000000 && tint(0xEEF3FA, dark, 0) == 0xFFEEF3FA);
    bool valid = true, rising = true;
    for (int percent = 0; percent <= 100; percent += 5) {
        for (std::uint32_t grey = 0; grey < 256; ++grey) {
            const std::uint32_t out = tint(grey << 16 | (255 - grey) << 8 | 0x40, dark, percent), alpha = out >> 24;
            valid &= (out >> 16 & 0xFF) <= alpha && (out >> 8 & 0xFF) <= alpha && (out & 0xFF) <= alpha; // Windows needs this.
            rising &= percent == 0 || alpha >= tint(grey << 16 | (255 - grey) << 8 | 0x40, dark, percent - 5) >> 24;
        }
    }
    check("never brighter than its alpha", valid);
    check("more tint is never clearer", rising);
    std::uint32_t row[] = {0x141821, 0x141821, 0xFFFFFF, 0x141821};
    TintPixels(row, 4, dark, 0);
    check("a row", row[0] == 0 && row[1] == 0 && row[2] >> 24 == 255 && row[3] == 0);
    std::puts(failures ? "" : "All passed");
    return failures;
}
