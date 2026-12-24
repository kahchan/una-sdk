// Draws the app icon, the Hut plate with a hill in place of the words: icon <size> > icon.rgba (raw, four bytes a pixel)
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "gui/Canvas.hpp"

int main(int, char **argv)
{
    const int size = std::atoi(argv[1]);
    static uint8_t px[kPixels];
    static Canvas c(px);
    constexpr uint8_t kWhite = rgb(3, 3, 3), kCobalt = rgb(0, 1, 2), kSky = rgb(1, 2, 3), kRed = rgb(3, 0, 0);
    c.clear(kCobalt);
    c.band(0, kSize, 104, kWhite);
    // The scale from 9 to 4 o'clock, in three inks.
    const uint8_t inks[] = {rgb(3, 3, 1), rgb(3, 2, 1), rgb(3, 1, 1)};
    for (int i = 0; i < 36; ++i) {
        const float a = -90 + i * 5.f;
        const Pt p[] = {onDial(a, 98), onDial(a + 5.6f, 98), onDial(a + 5.6f, 66), onDial(a, 66)};
        c.shape(p, 4);
        c.ink(inks[i / 12], true);
    }
    const Pt far[] = {{60, 236}, {128, 146}, {200, 236}}, near[] = {{20, 236}, {84, 172}, {150, 236}};
    c.shape(far, 3);
    c.ink(kSky);
    c.shape(near, 3);
    c.ink(kCobalt);

    const auto hand = [&](float grow, uint8_t colour) {
        const Pt l = onDial(-54, 11 + grow), r = onDial(126, 11 + grow), end = onDial(36, 100 + grow);
        const Pt p[] = {l, end, r};
        c.shape(p, 3);
        c.disc({kCentre, kCentre}, 20 + grow);
        c.ink(colour);
    };
    hand(6, kWhite);
    hand(0, kRed);
    c.disc({kCentre, kCentre}, 7);
    c.ink(kWhite);
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            if (std::hypot(x - 119.5, y - 119.5) > 103) px[y * kSize + x] = kCobalt;
        }
    }
    const float w = 240.f / size;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float sum[3] = {}, in = 0, n = 0;
            for (int v = int(y * w); v < int((y + 1) * w); ++v) {
                for (int u = int(x * w); u < int((x + 1) * w); ++u, ++n) {
                    if (std::hypot(u - 119.5f, v - 119.5f) < 119) {
                        ++in;
                        for (int k = 0; k < 3; ++k) sum[k] += (px[v * kSize + u] >> (4 - 2 * k) & 3) * 85.f;
                    }
                }
            }
            for (float s : sum) std::putchar(int(in ? s / in + .5f : 0));
            std::putchar(int(in / n * 255 + .5f));
        }
    }
}
