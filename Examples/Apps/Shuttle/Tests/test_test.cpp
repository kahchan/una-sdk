// Build and run, from this folder: c++ -std=c++17 -Wall -Wextra -I ../Software/Libs/Header test_test.cpp -o /tmp/test_test && /tmp/test_test
#include "Test.hpp"

#include <cassert>
#include <cstdio>

using namespace Shuttle;
using T = Test;

constexpr uint32_t kStart = 1000000;      // the clock does not start at 0
constexpr uint32_t kT0 = kStart + kCountInMs;

uint32_t at(uint32_t k) { return kT0 + beepOf(k).ms; }


// Runs to just before beep k has fired and returns a test sitting there.
T runTo(uint32_t k) {
    T t;
    t.start(kStart);
    for (uint32_t i = 0; i < 5; ++i) assert(t.poll(kStart + 1000 * i) == T::COUNT);
    for (uint32_t i = 0; i < k; ++i) assert(t.poll(at(i)) != T::NONE);
    return t;
}

int main() {
    // Count-in: 5,4,3,2,1 at +0..+4000, nothing between, then the level-1 start at +5000.
    {
        T t;
        assert(t.state() == T::READY && t.poll(kStart) == T::NONE);
        t.start(kStart);
        for (uint32_t i = 0; i < 5; ++i) {
            assert(t.nextDueMs() == kStart + 1000 * i);
            if (i) assert(t.poll(kStart + 1000 * i - 1) == T::NONE);
            assert(t.poll(kStart + 1000 * i) == T::COUNT && t.count() == 5 - i);
            assert(t.poll(kStart + 1000 * i) == T::NONE);
        }
        assert(t.nextDueMs() == kT0 && t.poll(kT0 - 1) == T::NONE && t.state() == T::COUNTIN);
        assert(t.poll(kT0) == T::LEVEL && t.state() == T::RUNNING);
        assert(t.firedK() == 0 && t.firedAtMs() == kT0 && t.level() == 1 && t.shuttle() == 1);
    }

    // The whole run: every beep fires exactly at its time, with the right class.
    {
        T t = runTo(1);
        for (uint32_t k = 1; k <= kTotalShuttles; ++k) {
            const Beep b = beepOf(k);
            assert(t.nextDueMs() == at(k));
            assert(t.poll(at(k) - 1) == T::NONE);
            const T::Event e = t.poll(at(k));
            assert(t.firedK() == k && t.firedAtMs() == at(k));
            if (k == kTotalShuttles) {
                assert(e == T::END);
                break;
            }
            assert(e == (b.shuttle == kShuttlesPerLevel[b.level - 1] ? T::LEVEL : T::SHUTTLE));
            assert(t.poll(at(k)) == T::NONE);
            assert(int32_t(t.nextDueMs() - at(k)) > 0);
            assert(t.shuttleStartMs() == at(k) && t.shuttleEndMs() == at(k + 1));
        }
        assert(t.state() == T::DONE && t.score() == kTotalShuttles);
        assert(t.scoreLevel() == 21 && t.scoreShuttle() == 15 && t.distance() == 4740 && t.vo2Tenths() == 30 * 37 - 244);
    }

    // Levels start where the table says: beeps 7, 15 are LEVEL; 1, 6, 8 are SHUTTLE.
    {
        T t = runTo(1);
        for (uint32_t k = 1; k <= 15; ++k) {
            const T::Event e = t.poll(at(k));
            assert(e == ((k == 7 || k == 15) ? T::LEVEL : T::SHUTTLE));
        }
    }

    // A press far from any beep is ignored; one within 2 s counts.
    {
        T t = runTo(11);   // beeps 1..10 fired; the next is 11
        assert(t.miss(at(10) + 3000) == T::IGNORED && !t.warning());
        assert(t.miss(at(11) - 2001) == T::IGNORED);
        assert(t.miss(at(11) - 2000) == T::FIRST_MISS && t.warning());
    }

    // First miss, then the next line is made: the warning clears 2 s after beep k+1 and the test goes on.
    {
        T t = runTo(31);   // beeps up to 30 fired
        assert(t.miss(at(30) + 100) == T::FIRST_MISS && t.warning());
        assert(t.miss(at(30) + 200) == T::IGNORED);   // duplicate
        assert(t.poll(at(31)) != T::NONE && t.warning());
        assert(t.nextDueMs() == at(31) + kMissWindowMs + 1);
        assert(t.poll(at(31) + kMissWindowMs) == T::NONE && t.warning());
        assert(t.poll(at(31) + kMissWindowMs + 1) == T::MISS_CLEARED && !t.warning());
        assert(t.poll(at(32)) != T::NONE && t.state() == T::RUNNING);
        // A press for beep 32 now is a fresh first miss, not an out.
        assert(t.miss(at(32)) == T::FIRST_MISS);
    }

    // Two misses in a row: out, scored at the last full shuttle before the first miss.
    {
        T t = runTo(31);
        assert(t.miss(at(30)) == T::FIRST_MISS);
        assert(t.poll(at(31)) != T::NONE);
        assert(t.miss(at(31) + 500) == T::OUT && t.state() == T::DONE);
        assert(t.score() == 29 && t.scoreLevel() == beepOf(29).level && t.scoreShuttle() == beepOf(29).shuttle);
        assert(t.distance() == 580 && t.vo2Tenths() == vo2maxTenths(beepOf(29).level));
        assert(t.poll(at(32)) == T::NONE && t.nextDueMs() == 0xFFFFFFFFu);
    }

    // Second miss pressed before beep k+1 fires.
    {
        T t = runTo(31);
        assert(t.miss(at(30)) == T::FIRST_MISS);
        assert(t.miss(at(31) - 100) == T::OUT && t.score() == 29);
    }

    // Miss on the very first beep, then the second: score 0 = level 1 shuttle 0.
    {
        T t = runTo(1);
        assert(t.miss(at(1) - 50) == T::FIRST_MISS);
        assert(t.poll(at(1)) != T::NONE && t.miss(at(2) - 50) == T::OUT);
        assert(t.score() == 0 && t.scoreLevel() == 1 && t.scoreShuttle() == 0 && t.distance() == 0);
    }

    // Stop scores the last completed shuttle, capped below an active warning.
    {
        T t = runTo(21);   // beeps up to 20 fired
        t.stop();
        assert(t.state() == T::DONE && t.score() == 20);
    }
    {
        T t = runTo(21);
        assert(t.miss(at(20)) == T::FIRST_MISS);
        t.stop();
        assert(t.score() == 19);
    }
    {
        T t = runTo(21);
        assert(t.miss(at(20)) == T::FIRST_MISS);
        assert(t.poll(at(21)) != T::NONE);
        t.stop();
        assert(t.score() == 19);   // the warning (beep 20) still caps it
    }
    {
        T t;
        t.start(kStart);
        t.stop();
        assert(t.state() == T::READY);
    }

    // Reset only leaves DONE, and a second test then runs from scratch.
    {
        T t = runTo(21);
        t.reset();
        assert(t.state() == T::RUNNING);
        t.stop();
        t.reset();
        assert(t.state() == T::READY && !t.warning() && t.score() == 0);
        t.start(kStart);
        assert(t.state() == T::COUNTIN);
    }

    std::puts("ok");
}
