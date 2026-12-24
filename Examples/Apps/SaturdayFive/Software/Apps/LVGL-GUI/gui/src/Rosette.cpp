#include "gui/Rosette.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

using Five::Line;
using Five::Pt;

namespace {
constexpr uint8_t kRamp[] = {kWhite, kPale, kGrey};

struct Spin {
    float c, s;
    explicit Spin(float deg) : c(cosf(deg * kTurn / 360)), s(sinf(deg * kTurn / 360)) {}
    Pt operator()(Pt p) const { return {kMid + p.x * c - p.y * s, kMid + p.x * s + p.y * c}; }
};
}

void Density::clear() { std::memset(mSum, 0, sizeof mSum); }

void Density::add(Canvas &pen, const Line &line, float deg)
{
    const Spin spin(deg);
    for (int i = 1; i < line.n; ++i) {
        pen.stroke(spin(line.at(i - 1)), spin(line.at(i)), .9f);
    }
    pen.addTo(mSum);
}

int Density::level(int k) const
{
    static constexpr uint8_t kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    static uint8_t sDark[256];     // of 16 pixels, how many are the darker grey
    if (!sDark[255]) {
        for (int i = 33; i < 256; ++i) {
            sDark[i] = static_cast<uint8_t>(lroundf(16 * (1 - expf((1 - i / 32.f) * .3f))));
        }
    }
    if (mSum[k] < 10) {
        return 0;
    }
    return 1 + (sDark[mSum[k]] > kBayer[(k / kSize % 4) * 4 + k % kSize % 4]);
}

void Plate::take(const Density &from, bool (Density::*test)(int k) const)
{
    std::memset(mBits, 0, sizeof mBits);
    for (int k = 0; k < kPixels; ++k) {
        mBits[k >> 3] |= (from.*test)(k) << (k & 7);
    }
}

Pt pointOf(const Line &line, float deg, float at)
{
    const int i = std::clamp(static_cast<int>(at), 0, line.n - 1), j = std::min(i + 1, line.n - 1);
    const float f = std::clamp(at - i, 0.f, 1.f);
    const Pt a = line.at(i), b = line.at(j);
    return Spin(deg)({a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f});
}

void strokeLine(Canvas &c, const Line &line, float deg, float from, float to, float width, bool dotted)
{
    from = std::max(from, 0.f);
    to = std::min(to, line.n - 1.f);
    for (int i = static_cast<int>(from); i < to; ++i) {
        const Pt a = pointOf(line, deg, std::max<float>(i, from)), b = pointOf(line, deg, std::min<float>(i + 1, to));
        if (dotted && line.estimated(i + 1)) {
            c.stroke(a, {a.x + (b.x - a.x) * .1f, a.y + (b.y - a.y) * .1f}, width);
        } else {
            c.stroke(a, b, width);
        }
    }
}

void Rosette::build(Canvas &pen, Density &work, const Line *const *weeks, int count, const Line *pencil, int skip)
{
    mCount = count;
    mDone = 0;
    work.clear();
    for (int i = 0; i < count; ++i) {
        if (weeks[i] && i != skip) {
            work.add(pen, *weeks[i], i * 360.f / count);
            mDone |= 1ull << i;
        }
    }
    mInk.take(work, &Density::inked);
    mDark.take(work, &Density::dark);
    work.clear();
    for (int i = 0; i < count && pencil; ++i) {
        if (!(mDone >> i & 1)) {
            work.add(pen, *pencil, i * 360.f / count);
        }
    }
    mPencil.take(work, &Density::any);
}

// pixel(k, x, y, level) gives the colour, or kWhite. x and y are from the centre.
template <typename Pixel> void Rosette::each(Canvas &c, Pixel pixel) const
{
    constexpr float kOut = 104, kIn = Five::kRoseIn - 1;
    c.clear(kWhite);
    for (int y = kMid - 104; y < kMid + 104; ++y) {
        const float v = y + .5f - kMid;
        for (int x = kMid - 104; x < kMid + 104; ++x) {
            const float u = x + .5f - kMid, r2 = u * u + v * v;
            if (r2 > kOut * kOut || r2 < kIn * kIn) {
                continue;
            }
            const int k = y * kSize + x, level = mInk.has(k) + mDark.has(k);
            c.px[k] = level ? pixel(x + y, u, v, level) : mPencil.has(k) && (x + y) % 3 == 0 ? kPale : kWhite;
        }
    }
    frame(c);
}

void Rosette::frame(Canvas &c) const
{
    c.arc(0, 360, 104.5f, .8f, kGrey);
    c.arc(0, 360, Five::kRoseIn - 1.5f, .8f, kGrey);
    for (int i = 0; i < mCount; ++i) {
        if (mDone >> i & 1) {
            const float deg = i * 360.f / mCount;
            c.stroke(onDial(deg, 107), onDial(deg, 111.5f), 2);
        }
    }
    c.ink(kBlack);
}

void Rosette::paint(Canvas &c) const
{
    each(c, [](int, float, float, int level) { return kRamp[level]; });
}

void Rosette::paintHushed(Canvas &c) const
{
    each(c, [](int odd, float, float, int level) { return odd & 1 ? kWhite : kRamp[level]; });
}

void Rosette::paintWave(Canvas &c, float startDeg, float wave) const
{
    const float cs = cosf(startDeg * kTurn / 360), sn = sinf(startDeg * kTurn / 360), front = wave * 430;
    const Sector passed(front), dry(front - 70);
    each(c, [&](int odd, float u, float v, int level) -> uint8_t {
        const float x = u * cs + v * sn, y = v * cs - u * sn;   // turned back, so that the wave starts at 12 o'clock
        if (!(front > 0 && passed.has(x, y))) {
            return odd & 1 ? kWhite : kRamp[level];
        }
        return front > 70 && dry.has(x, y) ? kRamp[level] : level > 1 ? kBlue : kSky;
    });
}
