#pragma once

#include <cstdint>

#include "Session.hpp"

namespace Ambush {

constexpr uint32_t kTargetPercent = 85;   // of the maximum heart rate
constexpr uint32_t kLagSecs = 20;         // the pulse follows the effort; no more than kWaitMin, so that two bursts never share a reading
constexpr uint32_t kScoredSecs = 20;      // a shorter burst is over before the pulse can show it: no hit, no miss
constexpr uint32_t kHitSamples = 2;       // one reading alone can be noise
constexpr uint32_t kMissSamples = 5;      // fewer trusted readings than this prove nothing
static_assert(kLagSecs <= kWaitMin, "windows must not overlap");

// Judges each burst from the pulse, from its start until kLagSecs after its end. It never controls a burst.
class Score {
public:
    static constexpr uint32_t kBytes = (kMaxBursts + 7) / 8;

    // A trusted reading at `sec` of the session.
    void sample(const Plan &plan, uint32_t sec, uint32_t bpm, uint32_t target)
    {
        advance(plan, sec);
        if (cur_ < plan.count && sec >= plan.bursts[cur_].at) {
            ++seen_;
            high_ += bpm >= target;
        }
    }

    // Closes every burst whose time is over. True if one was judged.
    bool advance(const Plan &plan, uint32_t sec)
    {
        const uint32_t before = judged_;
        while (cur_ < plan.count && sec >= plan.bursts[cur_].end() + kLagSecs) close(plan, true);
        return judged_ != before;
    }

    // The session ended early: the open burst can still be a hit, but not a miss.
    void finish(const Plan &plan)
    {
        if (cur_ < plan.count) close(plan, false);
    }

    uint8_t judged() const { return judged_; }
    const uint8_t *missed() const { return missed_; }   // a bit for each burst

private:
    void close(const Plan &plan, bool whole)
    {
        if (plan.bursts[cur_].secs < kScoredSecs) {
            // not judged
        } else if (high_ >= kHitSamples) {
            ++judged_;
        } else if (whole && seen_ >= kMissSamples) {
            ++judged_;
            missed_[cur_ / 8] |= uint8_t(1u << cur_ % 8);
        }
        ++cur_;
        seen_ = high_ = 0;
    }

    uint32_t cur_ = 0, seen_ = 0, high_ = 0;
    uint8_t  judged_ = 0;
    uint8_t  missed_[kBytes] = {};
};

inline bool isMissed(const uint8_t *missed, uint32_t burst) { return missed[burst / 8] >> burst % 8 & 1; }

} // namespace Ambush
