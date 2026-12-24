#pragma once

#include <algorithm>
#include <cstdint>

// The session logic: no SDK includes, and the caller supplies the clock and the seed. The service and the GUI build the
// same Plan from the same length and seed, so a short message carries a whole session.
namespace Ambush {

constexpr uint16_t kLengths[] = {8, 10, 12, 15, 18, 20, 25, 30, 40, 45, 50, 60, 75, 90, 120, 150, 180, 210, 240};
constexpr uint8_t  kLengthCount = sizeof kLengths / sizeof kLengths[0];
constexpr uint8_t  kDefaultLength = 1;

// The tuning. All times are seconds.
constexpr uint32_t kZoneMin = 180, kZoneMax = 600;   // warm-up is a sixth of the session within these; cool-down has only the maximum
constexpr uint32_t kBurstMin = 10, kBurstMax = 40, kBurstMean = 25;
constexpr uint32_t kWaitMin = 20;
constexpr uint32_t kFullEffort = 30;                 // minutes: up to this length a third of the middle part is hard
constexpr uint32_t maxWait(uint32_t minutes) { return 90 + (minutes > kFullEffort ? minutes - kFullEffort : 0); }
constexpr uint32_t meanWait(uint32_t minutes) { return 50 + (minutes > kFullEffort ? minutes - kFullEffort : 0) * 3 / 5; }

constexpr uint32_t warmUp(uint32_t minutes) { return std::clamp(minutes * 10, kZoneMin, kZoneMax); }
constexpr uint32_t coolDown(uint32_t minutes) { return std::min(minutes * 10, kZoneMax); }
constexpr uint32_t middle(uint32_t minutes) { return minutes * 60 - warmUp(minutes) - coolDown(minutes); }
constexpr uint32_t burstCount(uint32_t minutes)
{
    const uint32_t each = kBurstMean + meanWait(minutes);
    return (middle(minutes) + each / 2) / each;
}
constexpr uint32_t kMaxBursts = burstCount(kLengths[kLengthCount - 1]);

struct Burst {
    uint16_t at;     // seconds from the start of the session
    uint16_t secs;
    uint32_t end() const { return uint32_t(at) + secs; }
};

enum Phase : uint8_t { WARM, EASY, HARD, COOL };

struct Plan {
    uint16_t minutes = kLengths[kDefaultLength];
    uint8_t  count = 0;
    Burst    bursts[kMaxBursts] = {};

    Plan() = default;
    Plan(uint16_t mins, uint32_t seed) : minutes(mins), count(uint8_t(burstCount(mins))), rng_(seed)
    {
        // Lengths: random, then nudged until they add up, so that no session is all short or all long.
        uint32_t secs[kMaxBursts], sum = 0;
        const uint32_t hard = count * kBurstMean;
        for (uint32_t i = 0; i < count; ++i) sum += secs[i] = kBurstMin + below(kBurstMax - kBurstMin + 1);
        while (sum != hard) {
            uint32_t &s = secs[below(count)];
            if (sum < hard && s < kBurstMax) ++s, ++sum;
            else if (sum > hard && s > kBurstMin) --s, --sum;
        }
        // Waits: wait[i] comes before burst i. The first can be 0; the last one is before the cool-down.
        uint32_t wait[kMaxBursts + 1], cut[kMaxBursts + 1];
        uint32_t spare = middle(mins) - hard - count * kWaitMin;
        for (uint32_t i = 0; i < count; ++i) cut[i] = below(spare + 1);
        std::sort(cut, cut + count);
        cut[count] = spare;
        spare = 0;
        for (uint32_t i = 0; i <= count; ++i) {
            wait[i] = (i ? kWaitMin : 0) + cut[i] - (i ? cut[i - 1] : 0);
            if (wait[i] > maxWait(mins)) spare += wait[i] - maxWait(mins), wait[i] = maxWait(mins);
        }
        while (spare) {
            uint32_t &w = wait[below(count + 1)];
            const uint32_t add = std::min(spare, below(maxWait(mins) - w + 1));
            w += add;
            spare -= add;
        }
        uint32_t t = warmUp(mins);
        for (uint32_t i = 0; i < count; ++i) {
            t += wait[i];
            bursts[i] = {uint16_t(t), uint16_t(secs[i])};
            t += secs[i];
        }
    }

    uint32_t total() const { return minutes * 60u; }
    uint32_t coolAt() const { return total() - coolDown(minutes); }

    Phase phase(uint32_t sec) const
    {
        if (sec < warmUp(minutes)) return WARM;
        if (sec >= coolAt()) return COOL;
        for (uint32_t i = 0; i < count; ++i) {
            if (sec >= bursts[i].at && sec < bursts[i].end()) return HARD;
        }
        return EASY;
    }

    // What was done by `sec`.
    uint32_t started(uint32_t sec) const
    {
        uint32_t n = 0;
        while (n < count && bursts[n].at < sec) ++n;
        return n;
    }
    uint32_t hardSecs(uint32_t sec) const
    {
        uint32_t s = 0;
        for (uint32_t i = 0; i < started(sec); ++i) s += std::min<uint32_t>(bursts[i].secs, sec - bursts[i].at);
        return s;
    }

private:
    // splitmix32: the same numbers on the watch, in the simulator and in the tests.
    uint32_t next()
    {
        uint32_t z = rng_ += 0x9E3779B9u;
        z = (z ^ (z >> 16)) * 0x21F0AAADu;
        z = (z ^ (z >> 15)) * 0x735A2D97u;
        return z ^ (z >> 15);
    }
    uint32_t below(uint32_t n) { return uint32_t((uint64_t(next()) * n) >> 32); }

    uint32_t rng_ = 0;
};

class Session {
public:
    enum State : uint8_t { SETUP, RUNNING, PAUSED, DONE };
    enum Event : uint8_t { NONE, GO, EASE, COOLDOWN, END };

    void start(uint16_t minutes, uint32_t seed, uint32_t now)
    {
        if (state_ != SETUP) return;
        plan_ = Plan(minutes, seed);
        seed_ = seed;
        state_ = RUNNING;
        since_ = now;
        before_ = 0;
        next_ = 0;
    }

    // Poll first: a pause must not swallow an event that is due.
    void pause(uint32_t now)
    {
        if (state_ != RUNNING) return;
        before_ = elapsedMs(now);
        state_ = PAUSED;
    }
    void resume(uint32_t now)
    {
        if (state_ != PAUSED) return;
        since_ = now;
        state_ = RUNNING;
    }
    void finish()   // from a pause
    {
        if (state_ == PAUSED) state_ = DONE;
    }
    void reset() { if (state_ == DONE) state_ = SETUP; }

    // Call until it returns NONE.
    Event poll(uint32_t now)
    {
        if (state_ != RUNNING || elapsedMs(now) < dueMs()) return NONE;
        const uint32_t i = next_++;
        if (i < 2u * plan_.count) return i % 2 ? EASE : GO;
        if (i == 2u * plan_.count) return COOLDOWN;
        before_ = plan_.total() * 1000;
        state_ = DONE;
        return END;
    }

    // Until the next event; the caller must not show it to the user.
    uint32_t waitMs(uint32_t now) const
    {
        const uint32_t e = elapsedMs(now);
        return e < dueMs() ? dueMs() - e : 0;
    }

    uint32_t elapsedMs(uint32_t now) const { return state_ == RUNNING ? before_ + (now - since_) : before_; }
    State state() const { return state_; }
    const Plan &plan() const { return plan_; }
    uint32_t seed() const { return seed_; }

private:
    uint32_t dueMs() const
    {
        if (next_ < 2u * plan_.count) {
            const Burst &b = plan_.bursts[next_ / 2];
            return (next_ % 2 ? b.end() : b.at) * 1000u;
        }
        return (next_ == 2u * plan_.count ? plan_.coolAt() : plan_.total()) * 1000u;
    }

    Plan     plan_;
    State    state_ = SETUP;
    uint32_t seed_ = 0;
    uint32_t since_ = 0;    // the start or the last resume
    uint32_t before_ = 0;   // elapsed ms before since_
    uint32_t next_ = 0;     // events: GO and EASE of each burst, then COOLDOWN, then END
};

} // namespace Ambush
