// Build and run, from this folder (an argument writes a contact sheet there, as PPM):
// c++ -std=c++17 -O2 -Wall -Wextra -I ../Software/Libs/Header -I ../Software/Apps/LVGL-GUI/gui/include dial_test.cpp ../Software/Apps/LVGL-GUI/gui/src/Dial.cpp ../Software/Apps/LVGL-GUI/assets/images/glyphs.cpp -o /tmp/dial_test && /tmp/dial_test sheet.ppm
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

#include "gui/Dial.hpp"

using namespace Ambush;
using S = Session;

static uint16_t a[kDialSize * kDialSize], b[kDialSize * kDialSize];

int main(int argc, char **argv)
{
    // The dial must not give away what is still to come: with every later burst taken out, and the current one's end moved,
    // each picture of a run or a pause stays the same.
    for (uint16_t m : {uint16_t(8), uint16_t(18), uint16_t(240)}) {
        const Plan p(m, 5);
        for (uint32_t sec = 0; sec < p.total(); sec += m * 2) {
            Plan q = p;
            q.count = uint8_t(p.started(sec + 1));
            if (q.count && p.phase(sec) == HARD) q.bursts[q.count - 1].secs += 30;
            for (S::State st : {S::RUNNING, S::PAUSED}) {
                paintDial({st, sec, 0, {}}, p, a);
                paintDial({st, sec, 0, {}}, q, b);
                assert(std::memcmp(a, b, sizeof a) == 0);
            }
        }
    }
    // Hard must not depend on colour: in brightness alone, much more of the dial is dark than in Easy.
    {
        const Plan p(10, 21);
        auto dark = [&p](uint32_t sec) {
            paintDial({S::RUNNING, sec, 0, {}}, p, a);
            int n = 0;
            for (uint16_t c : a) n += (c >> 14) * 299 + (c >> 9 & 3) * 587 + (c >> 3 & 3) * 114 < 1500;
            return n;
        };
        assert(dark(p.bursts[1].at + 5u) > dark(p.bursts[1].at - 5u) + 8000);
    }
    if (argc > 1) {
        struct Shot { S::State st; uint16_t m; uint32_t sec; uint8_t judged = 0, missed = 0; };
        const Plan ten(10, 21), four(240, 21);
        const Shot shots[] = {
            {S::SETUP, 10, 0}, {S::RUNNING, 10, 150}, {S::RUNNING, 10, ten.bursts[1].end() + 5u}, {S::RUNNING, 10, ten.bursts[2].at + 8u}, {S::RUNNING, 10, 540}, {S::DONE, 10, 600},
            {S::PAUSED, 10, 330}, {S::SETUP, 18, 0}, {S::RUNNING, 60, 2000, 12, 0x24}, {S::DONE, 10, 600, 4, 0x4}, {S::RUNNING, 240, four.bursts[40].end() + 30u}, {S::DONE, 240, 14400, 60, 0x66}};
        const int cols = 6, rows = 2, w = cols * kDialSize, h = rows * kDialSize;
        std::vector<uint8_t> px(w * h * 3);
        for (int i = 0; i < cols * rows; ++i) {
            paintDial({shots[i].st, shots[i].sec, shots[i].judged, {shots[i].missed, shots[i].missed}}, Plan(shots[i].m, 21), a);
            for (int k = 0; k < kDialSize * kDialSize; ++k) {
                uint8_t *o = &px[((i / cols * kDialSize + k / kDialSize) * w + i % cols * kDialSize + k % kDialSize) * 3];
                o[0] = (a[k] >> 14) * 85, o[1] = (a[k] >> 9 & 3) * 85, o[2] = (a[k] >> 3 & 3) * 85;
            }
        }
        FILE *f = std::fopen(argv[1], "wb");
        std::fprintf(f, "P6 %d %d 255\n", w, h);
        std::fwrite(px.data(), 1, px.size(), f);
        std::fclose(f);
    }
    std::puts("dial_test: ok");
}
