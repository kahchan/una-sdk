#include "Climb.hpp"

#include <algorithm>
#include <cmath>

namespace Roc {

namespace {
constexpr float kBinsPerMinute = 60000.f / kBinMs;
constexpr uint32_t kGapMs = 60000;       // no pressure for this long: start again from the height now
constexpr int kStallBins = 6;            // a climb is over when it gains less than a metre in a minute
constexpr float kCalm = .4f;             // metres of scatter: indoors, or no wind
constexpr float kDrop = 1.5f;
constexpr uint32_t kSpeedMs = 4000;
constexpr float kLegs = .9f;             // metres a second
constexpr float kLiftBin = 1.0f;         // metres in a bin without steps
constexpr float kDriftOn = 5, kDriftOff = 2.5f;   // metres in ten minutes at rest
constexpr uint32_t kHoldBins = 360;      // nobody sat still for an hour: let it go
}

float Climb::height(float pa)
{
    return 44330.f * (1 - std::pow(pa / 101325.f, 1 / 5.255877f));
}

void Climb::open(uint32_t ms)
{
    if (!mStarted) {
        mStarted = true;
        mBinStart = ms;
        bin(mOpen) = Bin();
        return;
    }
    if (static_cast<int32_t>(ms - mBinStart) >= static_cast<int32_t>(kGapMs + kBinMs)) {
        mOpen += 3;                      // the two bins in between stay empty, so that nothing joins over the gap
        mBinStart = ms;
        mSamples = 0;
        mFirst = mOpen;
        for (uint32_t i = mOpen - 2; i != mOpen + 1; ++i) {
            bin(i) = Bin();
        }
        return;
    }
    while (static_cast<int32_t>(ms - mBinStart) >= static_cast<int32_t>(kBinMs)) {
        closeBin();
    }
}

void Climb::closeBin()
{
    Bin &b = bin(mOpen);
    if (mSamples) {
        const int n = mSamples;
        // The scatter around a straight line: stairs are a line, a gust is not.
        float sx = 0, sy = 0, sxx = 0, sxy = 0;
        for (int i = 0; i < n; ++i) {
            sx += i;
            sy += mSample[i] - mSample[0];
            sxx += i * i;
            sxy += i * (mSample[i] - mSample[0]);
        }
        const float slope = n > 1 ? (n * sxy - sx * sy) / (n * sxx - sx * sx) : 0, at0 = (sy - slope * sx) / n;
        float sum = 0;
        for (int i = 0; i < n; ++i) {
            const float d = mSample[i] - mSample[0] - at0 - slope * i;
            sum += d * d;
        }
        b.noise = n > 2 ? std::sqrt(sum / (n - 2)) : mNoise;
        b.top = b.bottom = n > 1 ? (mSample[0] + mSample[1]) / 2 : mSample[0];
        for (int i = 2; i < n; ++i) {
            b.top = std::max(b.top, (mSample[i - 1] + mSample[i]) / 2);
            b.bottom = std::min(b.bottom, (mSample[i - 1] + mSample[i]) / 2);
        }
        std::sort(mSample, mSample + n);
        b.height = n % 2 ? mSample[n / 2] : (mSample[n / 2 - 1] + mSample[n / 2]) / 2;
    } else {
        const Bin &before = bin(mOpen - 1);
        b.height = b.top = b.bottom = before.height;
        b.noise = before.noise;
    }
    mSamples = 0;
    mBinStart += kBinMs;
    ++mOpen;
    bin(mOpen) = Bin();
}

void Climb::pressure(uint32_t ms, float pa)
{
    if (!(pa > 20000.f && pa < 120000.f)) {
        return;
    }
    open(ms);
    const float h = height(pa);
    if (mSamples < kPerBin) {
        mSample[mSamples++] = h;
    }
    // The speed over the last 4 s or so: a lift is faster than any legs.
    for (uint32_t k = 1; k < std::min<uint32_t>(mRawCount + 1, kRaw); ++k) {
        const uint32_t at = (mRawCount - k) % kRaw, ago = ms - mRawMs[at];
        if (ago >= kSpeedMs) {
            if (ago < 2 * kSpeedMs && h - mRaw[at] > kLegs * ago / 1000 + 5 * std::max(0.f, mNoise - .25f)) {
                bin(mOpen).fast = true;
            }
            break;
        }
    }
    mRaw[mRawCount % kRaw] = h;
    mRawMs[mRawCount++ % kRaw] = ms;
}

void Climb::steps(uint32_t ms, uint32_t count)
{
    const uint32_t more = mHasSteps && count >= mStepCount ? count - mStepCount : 0;
    mHasSteps = true;
    mStepCount = count;
    if (!mStarted || !more) {
        return;
    }
    // The bin of these steps, which may be one that is over. The pressure alone opens new ones.
    const int32_t late = static_cast<int32_t>(mBinStart - ms);
    const uint32_t back = late > 0 ? (late + kBinMs - 1) / kBinMs : 0;
    if (back <= mOpen - mFirst && back < kBins / 2) {
        Bin &b = bin(mOpen - back);
        b.steps = static_cast<uint16_t>(std::min<uint32_t>(b.steps + more, 1000));
    }
}

bool Climb::next(uint32_t until, Gain &out)
{
    while (!mOuts) {
        // Bin mNext needs the whole of the next one.
        if (!mStarted || mOpen - mNext < 2 || static_cast<int32_t>(until - (mBinStart - (mOpen - mNext - 2) * kBinMs)) < 0) {
            return false;
        }
        judge(mNext++);
    }
    out = mOut[0];
    std::copy(mOut + 1, mOut + mOuts, mOut);
    --mOuts;
    return true;
}

uint32_t Climb::stepsIn(uint32_t from, uint32_t to)
{
    uint32_t n = 0;
    for (uint32_t i = from; i != to + 1; ++i) {
        n += bin(i).steps;
    }
    return n;
}

float Climb::least() const
{
    return std::max(kLeast, 5 * mNoise);
}

void Climb::give(Gain::Kind kind, float metres)
{
    if (mOuts < 4) {
        Gain &g = mOut[mOuts++];
        g.kind = kind;
        g.fresh = mGiven == 0;
        g.held = mHold;
        g.metres = metres;
    }
    mGiven += metres;
}

void Climb::rest(uint32_t i, float height)
{
    mRun = Run::NONE;
    mLow = height;
    mLowBin = i;
}

void Climb::begin(Run run, uint32_t i, float base)
{
    mRun = run;
    mBase = base;
    mPeak = mMark = bin(i).height;
    mTop = bin(i).top;
    mGiven = 0;
    mStall = 0;
}

void Climb::finish(uint32_t i, float height)
{
    if (mRun == Run::LIFT && mPeak - mBase >= std::max(kLeastLift, least())) {
        give(Gain::LIFT, mPeak - mBase);
    }
    rest(i, height);
}

void Climb::judge(uint32_t i)
{
    const Bin &b = bin(i);
    const float h = b.height;
    if (static_cast<int32_t>(i - mFirst) <= 0) {     // the start, or a gap
        finish(i, h);
        mLast = h;
        return;
    }
    mNoise += (b.noise - mNoise) * .2f;
    const float rise = h - mLast;
    const uint32_t steps = stepsIn(i - 1, i + 1);
    const bool carried = rise >= kLiftBin && (b.fast || bin(i - 1).fast || rise > kPerStep * steps);
    weather(i);
    const bool calm = mNoise < kCalm;

    if (mRun == Run::NONE) {
        mLow += (mHold ? kHoldCreep : kCreep) / kBinsPerMinute;
        if (h <= mLow || i - mLowBin > kBins - 8) {
            rest(i, h);
        } else if ((calm ? std::max(h, b.top - .3f) : h) - mLow >= least()) {
            // The low point is the lowest of many, so on its own it is a little too low.
            const float low = bin(mLowBin).height, before = bin(mLowBin - 1).height;
            const bool turned = before - low > 1 || (mLowBin == i - 1 && h - low > 1);   // down the stairs and at once up again
            const float base = static_cast<int32_t>(mLowBin - mFirst) <= 0 ? low : turned && calm ? bin(mLowBin).bottom : before > low && before - low < .5f ? (before + low) / 2 : low;
            const float gain = std::max(h, calm ? b.top - .3f : h) - base;
            if (gain <= kPerStep * stepsIn(mLowBin, i + 1) && !carried) {
                begin(Run::FOOT, i, base);
            } else if (gain >= .5f * (i - mLowBin)) {
                begin(Run::LIFT, i, base);
            } else {
                rest(i, h);              // slow and at rest: the weather, or a gentle road
            }
        }
    } else if (mRun == Run::FOOT) {
        if (carried) {                   // out of the stairs and into a lift
            const float base = mGiven > 0 ? mLast : mBase;
            begin(Run::LIFT, i, base);
        } else {
            // Two bins must agree, so that one gust is not a climb.
            const float sure = std::min(h, mLast) - mBase;
            if (sure >= least() && sure > mGiven) {
                give(Gain::FOOT, sure - mGiven);
            }
            mPeak = std::max(mPeak, h);
            mTop = std::max(mTop, b.top);
            if (h >= mMark + (mHold ? kHoldCreep : kCreep)) {
                mMark = h;
                mStall = 0;
            } else if (++mStall >= kStallBins) {
                rest(i, h);
            }
            if (h < mPeak - kDrop) {
                // Up and at once down again: the last bins do not show the whole of it.
                if (calm && mTop - mBase >= least() && mTop - mBase - mGiven > .5f) {
                    give(Gain::FOOT, mTop - mBase - mGiven);
                }
                rest(i, h);
            }
        }
    } else {
        if (!carried && (rise < .3f || steps >= 20)) {
            mPeak = std::max(mPeak, h);
            finish(i, h);
        } else {
            mPeak = std::max(mPeak, h);
        }
    }
    mLast = h;
}

// Only somebody at rest can tell the weather from a hill.
void Climb::weather(uint32_t i)
{
    if (mHold && i - mHoldBin > kHoldBins) {
        mHold = false;
    }
    if (i - mFirst <= kStill || stepsIn(i - kStill, i) > 10) {
        return;
    }
    const float drift = std::fabs(bin(i).height - bin(i - kStill).height);
    if (drift < kDriftOff) {
        mHold = false;
    } else if (drift >= kDriftOn) {
        for (uint32_t k = i - kStill + 1; k != i + 1; ++k) {
            if (std::fabs(bin(k).height - bin(k - 1).height) > kLiftBin) {
                return;                  // a lift or a car
            }
        }
        mHold = true;
        mHoldBin = i;
    }
}

Live Climb::live() const
{
    Live l;
    l.hold = mHold;
    l.ready = mStarted && mOpen - mFirst >= 2 && mRawCount >= 5;
    if (!l.ready) {
        return l;
    }
    // The slope of the last 20 s.
    const int n = static_cast<int>(std::min<uint32_t>(mRawCount, kRaw));
    const uint32_t newest = mRawMs[(mRawCount - 1) % kRaw];
    const float h0 = mRaw[(mRawCount - 1) % kRaw];
    float sx = 0, sy = 0, sxx = 0, sxy = 0, top = 0;
    int used = 0, tops = 0;
    for (int k = 0; k < n; ++k) {
        const uint32_t at = (mRawCount - 1 - k) % kRaw;
        const float x = (mRawMs[at] - newest + 20000u) / 60000.f, y = mRaw[at] - h0;
        if (newest - mRawMs[at] > 20000) {
            break;
        }
        sx += x;
        sy += y;
        sxx += x * x;
        sxy += x * y;
        ++used;
        if (newest - mRawMs[at] < 5000) {
            top += y;
            ++tops;
        }
    }
    const float d = used * sxx - sx * sx;
    l.rate = d > 1e-6f ? (used * sxy - sx * sy) / d : 0;
    const float now = h0 + top / tops;
    const uint32_t recent = mBins[mOpen % kBins].steps + mBins[(mOpen - 1) % kBins].steps;
    if (mRun == Run::NONE) {
        l.gain = now - mBins[mLowBin % kBins].height;
        l.rising = now - mLow >= least() && l.rate > 2;
        l.lift = l.rising && l.gain > kPerStep * (recent + mBins[(mOpen - 2) % kBins].steps);
    } else {
        l.rising = true;
        l.counted = mRun == Run::FOOT ? mGiven : 0;
        l.lift = mRun == Run::LIFT || (l.rate > 8 && recent < 5);
        l.gain = std::max(now, mRun == Run::FOOT ? mBase + mGiven : now) - mBase;
    }
    if (std::fabs(l.rate) < 1.5f) {
        l.rate = 0;
    }
    return l;
}

} // namespace Roc
