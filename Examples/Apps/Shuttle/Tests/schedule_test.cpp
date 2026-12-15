// Build and run, from this folder: c++ -std=c++17 -Wall -Wextra -I ../Software/Libs/Header schedule_test.cpp -o /tmp/schedule_test && /tmp/schedule_test
#include "Schedule.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>

using namespace Shuttle;

// fr.wikipedia.org/wiki/Test_de_Luc_Léger (Feb 2026): cumulative distance (m) and time (s) at the end of each level.
constexpr uint32_t kPubMetres[kLevels] = {140,  300,  460,  620,  800,  980,  1180, 1380, 1580, 1800, 2020,
                                          2260, 2500, 2760, 3020, 3280, 3560, 3840, 4140, 4440, 4740};
constexpr uint32_t kPubSeconds[kLevels] = {59,  123, 184, 242, 303, 362, 425,  485,  542,  603, 662,
                                           724, 783, 846, 906, 965, 1026, 1085, 1147, 1207, 1265};

int main() {
    double exactMs = 0;
    uint32_t k = 0;
    assert(beepOf(0).level == 1 && beepOf(0).shuttle == 0 && beepOf(0).ms == 0);
    for (uint8_t level = 1; level <= kLevels; ++level) {
        const uint8_t n = kShuttlesPerLevel[level - 1];
        const double t = 72000.0 / (halfKmh(level) / 2.0);

        // The 60 s rule: no other shuttle count gets closer to 60 s (level 2 is a tie, 56 s or 64 s).
        for (int j = 1; j < 30; ++j) assert(std::fabs(n * t - 60000) <= std::fabs(j * t - 60000) + 1e-6);

        for (uint8_t s = 1; s <= n; ++s) {
            const Beep prev = beepOf(k);
            const Beep b = beepOf(++k);
            exactMs += t;
            assert(b.level == level && b.shuttle == s);
            assert(b.ms > prev.ms && std::fabs(b.ms - exactMs) < 1.0);
        }

        assert(distanceMetres(level, n) == kPubMetres[level - 1]);
        assert(std::fabs(exactMs / 1000 - kPubSeconds[level - 1]) <= 0.5);
    }

    assert(beepOf(k + 1).level == 0);
    assert(vo2maxTenths(1) == 266);  // 6.0 x 8.5 - 24.4
    assert(vo2maxTenths(12) == 596); // 6.0 x 14.0 - 24.4

    std::printf("ok: %u shuttles, %u m, %.3f s\n", k, distanceMetres(kLevels, kShuttlesPerLevel[kLevels - 1]),
                beepOf(k).ms / 1000.0);
}
