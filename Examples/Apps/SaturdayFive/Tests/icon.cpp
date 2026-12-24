// Draws the app icon, a small rosette with one inked line: icon <size> > icon.rgba (raw, four bytes a pixel)
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "gui/Canvas.hpp"
#include "gui/Rosette.hpp"

int main(int, char **argv)
{
    const int size = std::atoi(argv[1]), lines = size > 40 ? 26 : 15;
    static uint8_t px[kPixels];
    static Canvas c(px);
    static Five::Track track;
    static Five::Calm calm;
    Five::Line line;
    Five::sampleTrack(track);
    calm.set(track);
    Five::lineFor(calm, Five::fitCourse(calm), line);
    const float w = 240.f / size;
    c.clear(kWhite);
    for (int i = 0; i < lines; ++i) {
        strokeLine(c, line, i * 360.f / lines, 0, line.n, w * .5f, false);
        c.ink(kGrey);
    }
    strokeLine(c, line, 0, 0, line.n, w * 3.4f, false);
    c.ink(kWhite);
    strokeLine(c, line, 0, 0, line.n, w * 2.1f, false);
    c.ink(kBlue);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float sum[3] = {}, in = 0, n = 0;
            for (int v = int(y * w); v < int((y + 1) * w); ++v) {
                for (int u = int(x * w); u < int((x + 1) * w); ++u, ++n) {
                    if (std::hypot(u + .5f - kMid, v + .5f - kMid) < 119) {
                        ++in;
                        for (int k = 0; k < 3; ++k) sum[k] += (c.px[v * kSize + u] >> (4 - 2 * k) & 3) * 85.f;
                    }
                }
            }
            for (float s : sum) std::putchar(int(in ? s / in + .5f : 0));
            std::putchar(int(in / n * 255 + .5f));
        }
    }
}
