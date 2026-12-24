// Build and run, from this folder: c++ -std=c++17 -Wall -Wextra -I ../Software/Libs/Header score_test.cpp -o /tmp/score_test && /tmp/score_test
#undef NDEBUG
#include <cassert>
#include <cstdio>

#include "Score.hpp"

using namespace Ambush;

int main()
{
    const Plan p(240, 9);
    constexpr uint32_t kTarget = 160;

    // A reading each second. Burst i % 4: 0 reaches the target late, 1 never does, 2 has one spike, 3 has no trusted reading.
    Score s;
    for (uint32_t sec = 0; sec <= p.total(); ++sec) {
        uint32_t bpm = 120;
        bool trusted = true;
        for (uint32_t i = 0; i < p.count; ++i) {
            const Burst b = p.bursts[i];
            if (sec < b.at || sec >= b.end() + kLagSecs) continue;
            if (i % 4 == 0 && sec >= b.end() + kLagSecs - 2) bpm = kTarget;
            if (i % 4 == 2 && sec == b.end()) bpm = 200;
            trusted = i % 4 != 3;
        }
        if (trusted) s.sample(p, sec, bpm, kTarget);
        else s.advance(p, sec);
    }
    uint32_t judged = 0, tooShort = 0;
    for (uint32_t i = 0; i < p.count; ++i) {
        const bool scored = p.bursts[i].secs >= kScoredSecs;
        tooShort += !scored;
        judged += scored && i % 4 != 3;
        assert(isMissed(s.missed(), i) == (scored && (i % 4 == 1 || i % 4 == 2)));
    }
    assert(s.judged() == judged && tooShort > 0);

    // A high pulse outside a burst's time does not count for it.
    Score out;
    const Burst b = p.bursts[0];
    assert(b.secs >= kScoredSecs);
    for (uint32_t sec = 0; sec < b.end() + 60; ++sec) out.sample(p, sec, sec < b.at || sec >= b.end() + kLagSecs ? 190 : 120, kTarget);
    assert(out.judged() == 1 && isMissed(out.missed(), 0));

    // Ended inside a burst: a hit counts, a miss does not.
    for (uint32_t bpm : {120u, 170u}) {
        Score e;
        for (uint32_t sec = b.at; sec < b.at + 8u; ++sec) e.sample(p, sec, bpm, kTarget);
        e.finish(p);
        assert(e.judged() == (bpm == 170) && !isMissed(e.missed(), 0));
    }
    // Every length: with the pulse always high or always low, the judged bursts are exactly those of 20 s and more.
    for (uint16_t m : kLengths) {
        for (uint32_t seed = 0; seed < 50; ++seed) {
            const Plan q(m, seed);
            for (uint32_t bpm : {120u, 170u}) {
                Score t;
                for (uint32_t sec = 0; sec <= q.total(); ++sec) t.sample(q, sec, bpm, kTarget);
                uint32_t scored = 0;
                for (uint32_t i = 0; i < q.count; ++i) {
                    const bool longOne = q.bursts[i].secs >= 20;
                    scored += longOne;
                    assert(isMissed(t.missed(), i) == (longOne && bpm == 120));
                }
                assert(t.judged() == scored);
            }
        }
    }
    std::puts("score_test: ok");
}
