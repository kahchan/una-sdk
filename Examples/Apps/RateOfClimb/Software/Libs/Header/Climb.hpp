#ifndef CLIMB_HPP
#define CLIMB_HPP

#include <cstdint>

// Metres climbed on foot, from air pressure and steps. No SDK includes, so Tests/climb_test.cpp feeds it made-up days.
//
// Time is cut into bins of 10 s. A bin is judged only when the next one is over, because a pedometer reports the first
// steps of a walk late. The pressure cannot say why it falls, so:
//   weather  is slower than kCreep, and the low point creeps up with it
//   a lift   rises without the steps for it
//   a gust   widens the scatter inside a bin, and that raises the least rise that counts
namespace Roc {

constexpr uint32_t kBinMs = 10000;

struct Gain {
    enum Kind : uint8_t { FOOT, LIFT };
    Kind  kind = FOOT;
    bool  fresh = false;     // the first metres of a new climb
    bool  held = false;      // climbed while the weather was moving
    float metres = 0;
};

struct Live {
    bool  ready = false;     // the height is known
    bool  hold = false;      // the weather moves too fast
    bool  rising = false, lift = false;
    float rate = 0;          // metres a minute
    float gain = 0;          // metres of the climb so far; a part of it may not be counted yet
    float counted = 0;       // ... the part that next() gave out
};

class Climb {
public:
    static constexpr float kLeast = 2.0f;       // metres; a low storey is 2.6
    static constexpr float kCreep = 1.0f;       // metres a minute; 7 hPa an hour, a violent front
    static constexpr float kHoldCreep = 3.0f;
    static constexpr float kPerStep = .35f;     // metres; two stairs at a time
    static constexpr float kLeastLift = 4.0f;   // a shorter ride is not worth a line in the day

    static float height(float pa);

    void pressure(uint32_t ms, float pa);
    void steps(uint32_t ms, uint32_t count);    // since boot

    // Judges the bins that ended before `until`. Returns true with one gain at a time; call it until it returns false.
    bool next(uint32_t until, Gain &out);
    Live live() const;
    bool hold() const { return mHold; }

private:
    static constexpr int kBins = 72, kPerBin = 10, kRaw = 20, kStill = 60;

    struct Bin { float height = 0, top = 0, bottom = 0, noise = 0; uint16_t steps = 0; bool fast = false; };
    enum class Run : uint8_t { NONE, FOOT, LIFT };

    Bin &bin(uint32_t i) { return mBins[i % kBins]; }
    void open(uint32_t ms);          // makes the bins up to this moment
    void closeBin();
    void judge(uint32_t i);
    void rest(uint32_t i, float height);
    void begin(Run run, uint32_t i, float base);
    void finish(uint32_t i, float height);
    void give(Gain::Kind kind, float metres);
    void weather(uint32_t i);
    uint32_t stepsIn(uint32_t from, uint32_t to);
    float least() const;

    Bin      mBins[kBins];
    bool     mStarted = false;
    uint32_t mBinStart = 0;          // of the open bin
    uint32_t mOpen = 0;              // its number
    uint32_t mNext = 0;              // the first bin that is not judged
    uint32_t mFirst = 0;             // the first bin since the last gap
    float    mSample[kPerBin] = {};
    uint8_t  mSamples = 0;
    bool     mHasSteps = false;
    uint32_t mStepCount = 0;

    float    mRaw[kRaw] = {};        // the last samples, for the needle
    uint32_t mRawMs[kRaw] = {};
    uint32_t mRawCount = 0;

    float    mNoise = .25f;
    float    mLow = 0;               // creeps up
    uint32_t mLowBin = 0;
    float    mLast = 0;
    Run      mRun = Run::NONE;
    float    mBase = 0, mPeak = 0, mTop = 0, mMark = 0, mGiven = 0;
    uint8_t  mStall = 0;
    bool     mHold = false;
    uint32_t mHoldBin = 0;
    Gain     mOut[4];
    uint8_t  mOuts = 0;
};

} // namespace Roc

#endif // CLIMB_HPP
