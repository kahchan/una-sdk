#pragma once

#include <cstdint>

namespace Shuttle {

constexpr uint8_t kLevels = 21;
constexpr uint32_t kShuttleMetres = 20;

// Léger 1984/1988: each level ends on the shuttle that brings it closest to 60 s.
constexpr uint8_t kShuttlesPerLevel[kLevels] = {7,  8,  8,  8,  9,  9,  10, 10, 10, 11, 11,
                                                12, 12, 13, 13, 13, 14, 14, 15, 15, 15};

// Level 1 is 8.5 km/h, then +0.5 km/h per level.
constexpr uint32_t halfKmh(uint8_t level) { return 16u + level; }

// 20 m at v km/h takes 72/v s. Truncation is under 1 µs per shuttle.
constexpr uint32_t shuttleUs(uint8_t level) { return 144000000u / halfKmh(level); }

// Round beep times up, so a beep is never early.
constexpr uint32_t ceilMs(uint64_t us) { return uint32_t((us + 999u) / 1000u); }

struct Beep {
    uint8_t level;
    uint8_t shuttle;
    uint32_t ms; // from test start
};

// Beep k ends global shuttle k; k = 0 is the start, reported as level 1 shuttle 0. Level 0 = past the end.
// ponytail: walks the 21 levels on each call; it runs once per beep, so a lookup table is not needed.
constexpr Beep beepOf(uint32_t k) {
    uint64_t t = 0;
    for (uint8_t level = 1; level <= kLevels; ++level) {
        const uint64_t us = shuttleUs(level);
        const uint32_t n = kShuttlesPerLevel[level - 1];
        if (k <= n) return {level, uint8_t(k), ceilMs(t + k * us)};
        k -= n;
        t += n * us;
    }
    return {0, 0, ceilMs(t)};
}

// Metres run after `shuttle` full shuttles of `level`.
constexpr uint32_t distanceMetres(uint8_t level, uint8_t shuttle) {
    uint32_t n = shuttle;
    for (uint8_t l = 1; l < level; ++l) n += kShuttlesPerLevel[l - 1];
    return n * kShuttleMetres;
}

// Léger 1988 adult equation, VO2max = 6.0 × speed − 24.4, in tenths of mL/kg/min.
constexpr int32_t vo2maxTenths(uint8_t level) { return 30 * int32_t(halfKmh(level)) - 244; }

} // namespace Shuttle
