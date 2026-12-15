#pragma once

#include <cstdint>

#include "Schedule.hpp"

namespace Shuttle {

constexpr uint32_t kCountInMs = 5000;
constexpr uint32_t kTicks = kCountInMs / 1000;
constexpr uint32_t kMissWindowMs = 2000;
constexpr uint32_t kTotalShuttles = distanceMetres(kLevels, kShuttlesPerLevel[kLevels - 1]) / kShuttleMetres;

class Test {
public:
    enum State : uint8_t { READY, COUNTIN, RUNNING, DONE };
    enum Event : uint8_t { NONE, COUNT, LEVEL, SHUTTLE, MISS_CLEARED, END };
    enum MissResult : uint8_t { IGNORED, FIRST_MISS, OUT };

    void start(uint32_t now) {
        if (state_ != READY) return;
        state_ = COUNTIN;
        t0_ = now + kCountInMs;
        ticks_ = 0;
    }

    // Call until it returns NONE.
    Event poll(uint32_t now) {
        if (state_ == COUNTIN) {
            if (ticks_ < kTicks) {
                if (before(now, tickAt(ticks_))) return NONE;
                count_ = uint8_t(kTicks - ticks_++);
                return COUNT;
            }
            if (before(now, t0_)) return NONE;
            state_ = RUNNING;
        }
        if (state_ != RUNNING) return NONE;
        if (!before(now, beepAt(nextK_))) {
            const uint32_t k = nextK_++;
            if (k == kTotalShuttles) {
                score_ = k;
                state_ = DONE;
                return END;
            }
            const Beep b = beepOf(k);
            return k == 0 || b.shuttle == kShuttlesPerLevel[b.level - 1] ? LEVEL : SHUTTLE;
        }
        if (warning_ && !before(now, clearAt())) {
            warning_ = 0;
            return MISS_CLEARED;
        }
        return NONE;
    }

    uint32_t nextDueMs() const {
        if (state_ == COUNTIN) return ticks_ < kTicks ? tickAt(ticks_) : t0_;
        if (state_ != RUNNING) return 0xFFFFFFFFu;
        uint32_t due = beepAt(nextK_);
        if (warning_) {
            if (before(clearAt(), due)) due = clearAt();
        }
        return due;
    }

    MissResult miss(uint32_t now) {
        if (state_ != RUNNING) return IGNORED;
        uint32_t k = nextK_;
        if (nextK_ > 1 && absDiff(now, beepAt(nextK_ - 1)) < absDiff(now, beepAt(nextK_))) k = nextK_ - 1;
        if (absDiff(now, beepAt(k)) > kMissWindowMs) return IGNORED;
        if (warning_ == k) return IGNORED;
        if (warning_ && warning_ + 1 == k) {
            score_ = warning_ - 1;
            state_ = DONE;
            return OUT;
        }
        warning_ = k;
        return FIRST_MISS;
    }

    // DONE back to READY, for another test.
    void reset() { if (state_ == DONE) *this = Test(); }

    // Poll first: the score counts beeps already fired.
    void stop() {
        if (state_ == COUNTIN) {
            state_ = READY;
        } else if (state_ == RUNNING) {
            score_ = nextK_ - 1;
            if (warning_ && warning_ - 1 < score_) score_ = warning_ - 1;
            state_ = DONE;
        }
    }

    State state() const { return state_; }
    bool active() const { return state_ == COUNTIN || state_ == RUNNING; }
    uint8_t count() const { return count_; }
    bool warning() const { return state_ == RUNNING && warning_; }
    uint32_t score() const { return score_; }
    uint32_t firedK() const { return nextK_ - 1; }
    uint32_t firedAtMs() const { return beepAt(firedK()); }

    // The shuttle being run: nextK_ is at least 1 once RUNNING.
    uint8_t level() const { return beepOf(shuttleK()).level; }
    uint8_t shuttle() const { return beepOf(shuttleK()).shuttle; }
    uint8_t shuttlesInLevel() const { return kShuttlesPerLevel[level() - 1]; }
    uint32_t shuttleStartMs() const { return beepAt(shuttleK() - 1); }
    uint32_t shuttleEndMs() const { return beepAt(shuttleK()); }

    uint8_t scoreLevel() const { return beepOf(score_).level; }
    uint8_t scoreShuttle() const { return beepOf(score_).shuttle; }
    uint32_t distance() const { return distanceMetres(scoreLevel(), scoreShuttle()); }
    int32_t vo2Tenths() const { return vo2maxTenths(scoreLevel()); }

private:
    static bool before(uint32_t a, uint32_t b) { return int32_t(a - b) < 0; }
    static uint32_t absDiff(uint32_t a, uint32_t b) { int32_t d = int32_t(a - b); return uint32_t(d < 0 ? -d : d); }
    uint32_t tickAt(uint32_t i) const { return t0_ - kCountInMs + 1000u * i; }
    uint32_t beepAt(uint32_t k) const { return t0_ + beepOf(k).ms; }
    uint32_t clearAt() const { return beepAt(warning_ + 1) + kMissWindowMs + 1; }
    uint32_t shuttleK() const { return nextK_ ? nextK_ : 1; }

    State state_ = READY;
    uint32_t t0_ = 0;
    uint32_t ticks_ = 0;
    uint32_t nextK_ = 0;
    uint32_t warning_ = 0;
    uint32_t score_ = 0;
    uint8_t count_ = 0;
};

} // namespace Shuttle
