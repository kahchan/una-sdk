#ifndef RUN_HPP
#define RUN_HPP

#include <cstdint>

#include "Route.hpp"

// One 5 km run, from GPS fixes and a clock. No SDK includes: Tests/run_test.cpp replays a track through it.
namespace Five {

constexpr float kFullM = 5000;
constexpr float kFinishM = 4800;       // from here Open means finish
constexpr float kNearlyM = 4500;       // from here the GPS may have measured short: ask, do not refuse
constexpr uint32_t kAskFromMs = 12 * 60000;   // without GPS, a shorter run than this was not 5 km
constexpr uint32_t kLostMs = 10000;    // no fix for this long: the GPS is lost

// When a run passed each 100 m as its own GPS measured them. Two runs on one course measure about the same, so the
// error of the GPS mostly drops out of the gap.
struct Splits {
    static constexpr uint8_t kStep = 100, kMax = 60;
    uint16_t secs = 0;       // the whole run; 0: there is no run
    uint16_t metres = 0;
    uint16_t at[kMax] = {};

    float timeAt(float m) const;     // seconds
    float metresAt(float t) const;
    static Splits even(uint16_t secs);
};

struct Geo { float lat = 0, lon = 0; };
Pt metresFrom(Geo origin, Geo p);
Geo placeAt(Geo origin, Pt p);      // the other way

class Run {
public:
    // course: the last run here, or nullptr. guess: how long 5 km may take, for the time before there is a pace.
    void start(uint32_t now, const Track *course, Geo courseStart, uint16_t guess);

    // After a copy from a file: the clock of the watch began again, and `elapsed` ms of the run are over.
    void resume(uint32_t now, uint32_t elapsed, const Track *course);

    // A position the sensor calls valid.
    void fix(uint32_t now, Geo p);
    // Call at least each second. True when the GPS was lost just now.
    bool tick(uint32_t now);

    bool     lost() const { return mLost; }
    float    metres() const { return mLive; }
    uint32_t metresAtMs() const { return mFixAt; }   // elapsed time at the last distance
    uint32_t elapsed(uint32_t now) const { return now - mStart; }
    float    timeAt(int km) const { return km ? mSplits.at[km * 1000 / Splits::kStep - 1] : 0; }

    // Open was pressed: remember this moment. The run goes on behind the question.
    void     mark(uint32_t now);
    uint32_t markedSecs() const { return mMark.ms / 1000; }
    float    markedMetres() const { return mMark.metres; }
    bool     markedLost() const { return mMark.lost; }

    // The run up to the mark. full: the runner says it was 5 km, so the missing end is borrowed.
    void     finish(bool full, Track &track, Splits &splits) const;

    bool     hasOrigin() const { return mHasOrigin; }
    Geo      origin() const { return mOrigin; }

private:
    void push(Pt p, uint32_t ms, bool est);
    void advance(float to, uint32_t ms);
    void bridge(Pt p, uint32_t ms);
    float pace() const;      // metres for each ms

    struct Mark { uint32_t ms = 0; float metres = 0; uint16_t n = 0; bool lost = false; Pt at = {}; };

    Track        mTrack;
    Splits       mSplits;
    const Track *mCourse = nullptr;
    Geo          mOrigin;
    bool         mHasOrigin = false;
    uint32_t     mStart = 0;
    uint32_t     mFixAt = 0;        // elapsed ms of the last good fix
    uint32_t     mGuessMs = 0;
    Pt           mAnchor = {}, mLast = {};
    float        mTotal = 0;        // metres to the anchor
    float        mLive = 0;
    float        mGrain = 10;       // metres between two saved points
    uint8_t      mOdd = 0;          // fixes in a row that were too far away to be true
    bool         mAnchored = false;
    bool         mLost = false;
    Mark         mMark;
};

} // namespace Five

#endif // RUN_HPP
