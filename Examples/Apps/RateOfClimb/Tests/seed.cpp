// Writes the log of somebody who has used the app for a while: seed <file> <total metres> <day, since 1970>
#include <algorithm>
#include <cstdio>
#include <cstdlib>

#include "Log.hpp"

int main(int, char **argv)
{
    using namespace Roc;
    static Log log;
    const uint32_t total = std::strtoul(argv[2], nullptr, 10) * 10;
    const int32_t today = std::atoi(argv[3]);
    static const uint16_t kDm[] = {0, 880, 410, 1820, 0, 2350, 640};
    log.seen = true;
    for (int i = 6; i >= 0; --i) {
        for (uint32_t left = kDm[i], k = 0; left; ++k) {
            Gain g;
            g.fresh = true;
            const uint32_t dm = std::min<uint32_t>(left, 430);
            g.metres = dm / 10.f;
            log.add(g, today - i, static_cast<uint16_t>(500 + k * 95));
            left -= dm;
        }
    }
    log.total = total;
    log.reached = 0;
    while (log.reached < kPeaks && total >= kPeak[log.reached].metres * 10u) ++log.reached;
    log.shown = log.reached;
    std::FILE *f = std::fopen(argv[1], "wb");
    return !f || std::fwrite(&log, sizeof log, 1, f) != 1 || std::fclose(f);
}
