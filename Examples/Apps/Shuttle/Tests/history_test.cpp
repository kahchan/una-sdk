// Build and run, from this folder: c++ -std=c++17 -Wall -Wextra -I ../Software/Libs/Header history_test.cpp -o /tmp/history_test && /tmp/history_test
#include "History.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>

using namespace Shuttle;

Result res(uint8_t n) { return {26, 12, n, uint8_t(1 + n % 21), n, uint8_t(150 + n)}; }

int main() {
    History h;
    assert(h.size() == 0);

    h.add(res(1));
    h.add(res(2));
    assert(h.size() == 2 && h[0].day == 2 && h[1].day == 1);   // newest first

    for (uint8_t i = 3; i <= 15; ++i) h.add(res(i));
    assert(h.size() == kHistoryMax && h[0].day == 15 && h[9].day == 6);   // capped, oldest dropped

    uint8_t buf[History::kFileSize];
    h.encode(buf);
    History g;
    assert(g.decode(buf, sizeof buf) && g.size() == kHistoryMax);
    for (uint8_t i = 0; i < kHistoryMax; ++i) assert(std::memcmp(&g[i], &h[i], sizeof(Result)) == 0);

    History part;
    part.add({26, 12, 14, 1, 0, 0});   // a score of 0 is kept
    part.encode(buf);
    assert(g.decode(buf, sizeof buf) && g.size() == 1 && g[0].shuttle == 0);

    // Corrupt or missing: empty, never half a record.
    h.encode(buf);
    assert(!g.decode(buf, sizeof buf - 1) && g.size() == 0);   // torn write
    assert(!g.decode(buf, 0) && g.size() == 0);                // missing
    uint8_t bad[History::kFileSize];
    std::memcpy(bad, buf, sizeof buf); bad[5] ^= 1;
    assert(!g.decode(bad, sizeof bad) && g.size() == 0);       // bit flip: sum
    std::memcpy(bad, buf, sizeof buf); bad[0] = 2;
    assert(!g.decode(bad, sizeof bad));                        // version
    std::memcpy(bad, buf, sizeof buf); bad[1] = 11;
    assert(!g.decode(bad, sizeof bad));                        // count
    std::memcpy(bad, buf, sizeof buf); bad[2 + 1] = 13; // month 13, sum fixed below
    {
        uint8_t s = 0;
        for (size_t i = 0; i + 1 < sizeof bad; ++i) s = uint8_t(s + bad[i]);
        bad[sizeof bad - 1] = s;
    }
    assert(!g.decode(bad, sizeof bad) && g.size() == 0);       // month the GUI cannot draw
    std::memcpy(bad, buf, sizeof buf); bad[2 + 2] = 32;
    {
        uint8_t s = 0;
        for (size_t i = 0; i + 1 < sizeof bad; ++i) s = uint8_t(s + bad[i]);
        bad[sizeof bad - 1] = s;
    }
    assert(!g.decode(bad, sizeof bad) && g.size() == 0);       // day the GUI cannot draw

    std::puts("history_test ok");
}
