// Build and run, from this folder: c++ -std=c++17 -O2 -Wall -Wextra -I ../Software/Libs/Header session_test.cpp -o /tmp/session_test && /tmp/session_test
#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <set>

#include "Session.hpp"

using namespace Ambush;

int main()
{
    std::printf(" min  warm  cool bursts  hard%%  longest wait (median of sessions, max allowed)\n");
    for (uint16_t m : kLengths) {
        std::set<uint32_t> firsts;
        uint32_t longest[1000];
        for (uint32_t seed = 0; seed < 1000; ++seed) {
            const Plan p(m, seed);
            assert(p.count >= 3 && p.count <= kMaxBursts);
            uint32_t end = warmUp(m), hard = 0, worst = 0;
            for (uint32_t i = 0; i < p.count; ++i) {
                const Burst b = p.bursts[i];
                const uint32_t wait = b.at - end;
                assert(b.at >= end && b.secs >= kBurstMin && b.secs <= kBurstMax);
                assert((i == 0 || wait >= kWaitMin) && wait <= maxWait(m));
                worst = std::max(worst, wait);
                end = b.end();
                hard += b.secs;
                assert(p.phase(b.at) == HARD && p.phase(b.end() - 1) == HARD && p.phase(b.end()) == EASY);
            }
            assert(p.coolAt() - end >= kWaitMin && p.coolAt() - end <= maxWait(m));
            assert(hard == p.count * kBurstMean && p.hardSecs(p.total()) == hard && p.started(p.total()) == p.count);
            assert(p.phase(0) == WARM && p.phase(p.coolAt()) == COOL);
            longest[seed] = std::max(worst, p.coolAt() - end);
            firsts.insert(p.bursts[0].at);

            const Plan same(m, seed);
            for (uint32_t i = 0; i < p.count; ++i) assert(same.bursts[i].at == p.bursts[i].at && same.bursts[i].secs == p.bursts[i].secs);
        }
        assert(firsts.size() > 20);   // the first burst is a surprise
        std::sort(longest, longest + 1000);
        std::printf("%4u %5u %5u %6u %6u %8u %u\n", m, unsigned(warmUp(m)), unsigned(coolDown(m)), unsigned(burstCount(m)),
                    unsigned(burstCount(m) * kBurstMean * 100 / middle(m)), unsigned(longest[500]), unsigned(maxWait(m)));
    }

    // Every event fires once, in order and on time, over a clock that wraps and a pause in each burst.
    for (uint16_t m : {uint16_t(8), uint16_t(240)}) {
        Session s;
        uint32_t now = 0xFFFFFFFFu - 200000, paused = 0;
        const uint32_t t0 = now;
        s.start(m, 7, now);
        s.start(m, 8, now);   // ignored
        assert(s.seed() == 7);
        for (uint32_t i = 0; i < 2u * s.plan().count + 2; ++i) {
            assert(s.poll(now) == Session::NONE);
            now += s.waitMs(now);
            assert(s.poll(now - 1) == Session::NONE);
            const Session::Event e = s.poll(now);
            const uint32_t sec = (now - t0 - paused) / 1000;
            assert(s.elapsedMs(now) == sec * 1000);
            if (i < 2u * s.plan().count) {
                const Burst &b = s.plan().bursts[i / 2];
                assert(e == (i % 2 ? Session::EASE : Session::GO) && sec == (i % 2 ? b.end() : b.at));
                if (e == Session::GO) {
                    s.pause(now += 1500);
                    paused += 60000;
                    now += 60000;
                    assert(s.poll(now) == Session::NONE);
                    s.resume(now);
                }
            } else if (e == Session::COOLDOWN) {
                assert(sec == s.plan().coolAt());
            } else {
                assert(e == Session::END && sec == m * 60u && s.state() == Session::DONE);
            }
        }
        s.reset();
        assert(s.state() == Session::SETUP);
    }

    // Ended early: only what was done counts.
    {
        Session s;
        s.start(10, 3, 0);
        const Burst b = s.plan().bursts[0];
        const uint32_t now = (b.at + 5) * 1000;
        while (s.poll(now) != Session::NONE) {}
        s.finish();   // not from a run
        assert(s.state() == Session::RUNNING);
        s.pause(now);
        s.finish();
        const uint32_t sec = s.elapsedMs(now + 99999) / 1000;
        assert(s.state() == Session::DONE && s.plan().started(sec) == 1 && s.plan().hardSecs(sec) == 5);
    }
    std::puts("session_test: ok");
}
