#include "Run.hpp"

#include <algorithm>
#include <cmath>

namespace Five {

namespace {
constexpr float kMetresPerDegree = 111195;
constexpr float kFastest = .009f;     // metres for each ms; nobody runs this fast, so the fix is wrong
constexpr uint8_t kOddMax = 5;        // but this many in a row are right, and the earlier ones were wrong
constexpr float kOnCourse = 40;       // metres

TrackPt pack(Pt p, uint32_t ms, bool est)
{
    const auto half = [](float v) { return static_cast<int16_t>(std::clamp(lroundf(v * 2), -32767L, 32767L)); };
    return {half(p.x), half(p.y), static_cast<uint16_t>(std::min<uint32_t>(ms / 1000, 0x7FFF) | (est ? kEstimated : 0))};
}

// Adds the points of `course` between two distances along it, with times spread evenly.
template <typename Push>
void borrow(const Track &course, float from, float to, uint32_t fromMs, uint32_t toMs, float grain, Push push)
{
    float d = 0, last = from;
    for (int i = 1; i < course.n && d < to; ++i) {
        d += distance(course.p[i - 1].at(), course.p[i].at());
        if (d > from && d < to && d - last >= grain) {
            push(course.p[i].at(), fromMs + static_cast<uint32_t>((toMs - fromMs) * ((d - from) / (to - from))));
            last = d;
        }
    }
}

float lengthOf(const Track &t)
{
    float d = 0;
    for (int i = 1; i < t.n; ++i) {
        d += distance(t.p[i - 1].at(), t.p[i].at());
    }
    return d;
}
}

float Splits::timeAt(float m) const
{
    if (m >= metres) {
        return secs;
    }
    const int i = std::max(0, static_cast<int>(m)) / kStep;      // hundreds passed
    const int full = std::min<int>(metres / kStep, kMax);
    const float t0 = i ? at[std::min(i, full) - 1] : 0, m0 = std::min(i, full) * kStep;
    const float t1 = i < full ? at[i] : secs, m1 = i < full ? m0 + kStep : metres;
    return m1 > m0 ? t0 + (t1 - t0) * (m - m0) / (m1 - m0) : t1;
}

float Splits::metresAt(float t) const
{
    if (t >= secs) {
        return metres;
    }
    float lo = 0, hi = metres;
    for (int i = 0; i < 14; ++i) {
        const float m = (lo + hi) / 2;
        (timeAt(m) <= t ? lo : hi) = m;
    }
    return lo;
}

Splits Splits::even(uint16_t secs)
{
    Splits s;
    s.secs = secs;
    s.metres = static_cast<uint16_t>(kFullM);
    for (int i = 0; i < s.metres / kStep; ++i) {
        s.at[i] = static_cast<uint16_t>(lroundf(secs * (i + 1.f) * kStep / kFullM));
    }
    return s;
}

Pt metresFrom(Geo o, Geo p)
{
    return {(p.lon - o.lon) * kMetresPerDegree * cosf(o.lat * .01745329f), (p.lat - o.lat) * kMetresPerDegree};
}

Geo placeAt(Geo o, Pt p)
{
    return {o.lat + p.y / kMetresPerDegree, o.lon + p.x / (kMetresPerDegree * cosf(o.lat * .01745329f))};
}

void Run::start(uint32_t now, const Track *course, Geo courseStart, uint16_t guess)
{
    *this = Run();
    mStart = now;
    mCourse = course && course->n > 1 ? course : nullptr;
    mGuessMs = guess * 1000u;
    if (mCourse) {
        mOrigin = courseStart;
        mHasOrigin = true;
    }
}

void Run::resume(uint32_t now, uint32_t elapsed, const Track *course)
{
    mStart = now - elapsed;
    mCourse = course && course->n > 1 ? course : nullptr;
}

float Run::pace() const
{
    return mLive > 300 && mFixAt ? mLive / mFixAt : kFullM / mGuessMs;
}

void Run::fix(uint32_t now, Geo g)
{
    const uint32_t ms = now - mStart;
    if (!mHasOrigin) {
        mOrigin = g;
        mHasOrigin = true;
    }
    const Pt p = metresFrom(mOrigin, g);
    if (!mAnchored && ms < kLostMs) {
        mAnchored = true;
        mAnchor = p;
        push(p, ms, false);
    } else if (!mAnchored || mLost) {
        bridge(p, ms);
    } else {
        const uint32_t dt = ms - mFixAt;
        if (distance(p, mLast) > 15 + kFastest * dt && ++mOdd < kOddMax) {
            return;
        }
        if (mOdd >= kOddMax) {
            bridge(p, ms);
        } else {
            const float step = distance(p, mAnchor);
            advance(mTotal + step, ms);
            // Summing every fix would add up its jitter: count from one point to the next one 10 m away.
            if (step >= mGrain) {
                mTotal += step;
                mAnchor = p;
                push(p, ms, false);
            }
        }
    }
    mOdd = 0;
    mLost = false;
    mLast = p;
    mFixAt = ms;
}

bool Run::tick(uint32_t now)
{
    if (!mLost && now - mStart >= mFixAt + kLostMs) {
        mLost = true;
        return true;
    }
    return false;
}

// Moves the distance on and notes the time at each 100 m on the way.
void Run::advance(float to, uint32_t ms)
{
    if (to <= mLive) {
        return;
    }
    for (int i = static_cast<int>(mLive) / Splits::kStep; i < Splits::kMax && (i + 1) * Splits::kStep <= to; ++i) {
        const float f = ((i + 1) * Splits::kStep - mLive) / (to - mLive);
        mSplits.at[i] = static_cast<uint16_t>(lroundf((mFixAt + f * (ms - mFixAt)) / 1000));
    }
    mLive = to;
}

// The GPS is back. How far did the run get in between?
void Run::bridge(Pt p, uint32_t ms)
{
    const float straight = mAnchored ? distance(p, mAnchor) : 0, expect = mLive + pace() * (ms - mFixAt);
    float to = -1;
    if (mCourse) {
        // On an out-and-back or on laps one place comes more than once: take the time that fits the pace best.
        float d = 0, best = 1e9f;
        for (int i = 1; i < mCourse->n; ++i) {
            const Pt a = mCourse->p[i - 1].at(), b = mCourse->p[i].at();
            const float l = distance(a, b);
            const float t = l > 0 ? std::clamp(((p.x - a.x) * (b.x - a.x) + (p.y - a.y) * (b.y - a.y)) / (l * l), 0.f, 1.f) : 0;
            const float s = d + l * t, off = distance(p, {a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t});
            if (off < kOnCourse && s >= mLive && fabsf(s - expect) + off < best) {
                best = fabsf(s - expect) + off;
                to = s;
            }
            d += l;
        }
    }
    const bool known = to >= 0;
    if (!known) {
        to = std::max(expect, mLive + straight);
    }
    if (known) {
        borrow(*mCourse, mLive, to, mFixAt, ms, mGrain, [this](Pt q, uint32_t t) { push(q, t, true); });
    }
    advance(to, ms);
    mTotal = mLive;
    mAnchor = p;
    mAnchored = true;
    push(p, ms, true);
}

void Run::push(Pt p, uint32_t ms, bool est)
{
    if (mTrack.n == Track::kMax) {   // a much longer way than 5 km: keep every second point
        for (int i = 0; i < Track::kMax / 2; ++i) {
            mTrack.p[i] = mTrack.p[i * 2];
        }
        mTrack.n = Track::kMax / 2;
        mMark.n = (mMark.n + 1) / 2;
        mGrain *= 2;
    }
    mTrack.p[mTrack.n++] = pack(p, ms, est);
}

void Run::mark(uint32_t now)
{
    mMark = {now - mStart, mLive, mTrack.n, mLost, mLast};
}

void Run::finish(bool full, Track &track, Splits &splits) const
{
    std::copy(mTrack.p, mTrack.p + mMark.n, track.p);
    track.n = mMark.n;
    const auto add = [&track](Pt p, uint32_t ms, bool est) {
        if (track.n < Track::kMax) {
            track.p[track.n++] = pack(p, ms, est);
        }
    };
    splits = mSplits;
    float metres = mMark.metres;
    if (!mMark.lost) {
        if (mAnchored) {
            add(mMark.at, mMark.ms, false);
        }
    } else if (full) {
        const float end = mCourse ? std::max(lengthOf(*mCourse), metres) : std::max(metres, kFullM);
        if (mCourse) {
            borrow(*mCourse, metres, end, mFixAt, mMark.ms, mGrain, [&add](Pt q, uint32_t t) { add(q, t, true); });
            add(mCourse->p[mCourse->n - 1].at(), mMark.ms, true);
        }
        const uint32_t from = std::min(mFixAt, mMark.ms);
        for (int i = static_cast<int>(metres) / Splits::kStep; i < Splits::kMax && (i + 1) * Splits::kStep <= end; ++i) {
            const float f = ((i + 1) * Splits::kStep - metres) / (end - metres);
            splits.at[i] = static_cast<uint16_t>(lroundf((from + f * (mMark.ms - from)) / 1000));
        }
        metres = end;
    }
    splits.secs = static_cast<uint16_t>(std::min<uint32_t>(mMark.ms / 1000, 0xFFFF));
    splits.metres = static_cast<uint16_t>(std::min(metres, 65535.f));
}

} // namespace Five
