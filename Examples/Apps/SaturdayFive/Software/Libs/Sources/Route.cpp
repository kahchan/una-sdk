#include "Route.hpp"

#include <algorithm>
#include <cmath>

namespace Five {

namespace {
constexpr float kTau = 6.2831853f;
constexpr float kStep = 20;       // metres between the smoothed points
constexpr int   kHalf = 7;        // points to each side in the average

// Up to Line::kMax points, evenly picked, with the first and the last.
struct Pick {
    int n, of;
    Pick(int from, int max) : n(std::min(from, max)), of(from) {}
    int operator()(int i) const { return n < 2 ? 0 : (i * (of - 1) + (n - 1) / 2) / (n - 1); }
};
}

float distance(Pt a, Pt b)
{
    return sqrtf((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y));
}

void Calm::set(const Track &track)
{
    n = 0;
    if (!track.n) {
        return;
    }
    float len = 0;
    for (int i = 1; i < track.n; ++i) {
        len += distance(track.p[i - 1].at(), track.p[i].at());
    }
    const float step = std::max(kStep, len / (kMax - 2));
    static Pt raw[kMax];
    float need = 0;
    for (int i = 1; i < track.n; ++i) {
        const Pt a = track.p[i - 1].at(), b = track.p[i].at();
        const float l = distance(a, b);
        float t = need;
        for (; t < l && n < kMax - 1; t += step) {
            raw[n] = {a.x + (b.x - a.x) * t / l, a.y + (b.y - a.y) * t / l};
            est[n++] = track.p[i].est();
        }
        need = t - l;
    }
    raw[n] = track.p[track.n - 1].at();
    est[n++] = track.p[track.n - 1].est();

    for (int i = 0; i < n; ++i) {
        const int e = std::min({kHalf, i, n - 1 - i});
        float x = 0, y = 0, sum = 0;
        for (int j = -e; j <= e; ++j) {
            const float w = 1 - static_cast<float>(std::abs(j)) / (e + 1);
            x += raw[i + j].x * w;
            y += raw[i + j].y * w;
            sum += w;
        }
        p[i] = {x / sum, y / sum};
    }
}

Fit fitBetween(const Pt *p, int n, float outer, float inner)
{
    Fit best;
    float ext = 0;
    for (int i = 0; i < n; ++i) {
        ext = std::max(ext, distance(p[i], p[0]));
    }
    if (ext < 50) {
        return best;
    }
    const float top = 400 / ext, in2 = inner * inner, out2 = (outer + 1.5f) * (outer + 1.5f);
    for (int deg = 0; deg < 360; deg += 3) {
        const float c = cosf(deg * kTau / 360), s = sinf(deg * kTau / 360);
        const auto fits = [&](float k) {
            for (int i = 0; i < n; ++i) {
                const float x = (p[i].x - p[0].x) * k, y = (p[i].y - p[0].y) * k;
                const float u = x * c - y * s, v = x * s + y * c - outer, r2 = u * u + v * v;
                if (r2 > out2 || r2 < in2) {
                    return false;
                }
            }
            return true;
        };
        if (!fits(std::max(best.scale, 1e-4f))) {   // this turn cannot beat the best one
            continue;
        }
        float lo = best.scale, hi = top;
        for (int k = 0; k < 12; ++k) {
            const float m = (lo + hi) / 2;
            (fits(m) ? lo : hi) = m;
        }
        if (lo > best.scale) {
            best = {c, s, lo};
        }
    }
    return best;
}

Fit fitCourse(const Calm &calm)
{
    static Pt few[Line::kMax];
    const Pick pick(calm.n, Line::kMax);
    for (int i = 0; i < pick.n; ++i) {
        few[i] = calm.p[pick(i)];
    }
    return fitBetween(few, pick.n, kRoseOut, kRoseIn);
}

void lineFor(const Calm &calm, const Fit &fit, Line &out)
{
    const Pick pick(calm.n, Line::kMax);
    out = Line();
    if (fit.scale <= 0) {
        return;
    }
    out.n = static_cast<uint8_t>(pick.n);
    for (int i = 0; i < pick.n; ++i) {
        const int from = pick(i);
        const Pt q = calm.p[from];
        float x = (q.x * fit.c - q.y * fit.s) * fit.scale, y = (q.x * fit.s + q.y * fit.c) * fit.scale - kRoseOut;
        // A later run is never exactly on the first one: keep it in the ring, clear of the numbers.
        const float r = sqrtf(x * x + y * y), k = r < 1 ? 1 : std::clamp(r, kRoseIn - .5f, kRoseOut + 1.5f) / r;
        out.x[i] = static_cast<int16_t>(lroundf(x * k * 128));
        out.y[i] = static_cast<int16_t>(lroundf(y * k * 128));
        if (calm.est[from]) {
            out.est[i >> 3] |= 1 << (i & 7);
        }
    }
}

void refit(const Line &in, float outer, float inner, Line &out)
{
    static Pt q[Line::kMax];
    for (int i = 0; i < in.n; ++i) {
        q[i] = in.at(i);
        // fitBetween() stops looking at 400 px, so give it a track in "metres".
        q[i] = {q[i].x * 10, q[i].y * 10};
    }
    const Fit fit = fitBetween(q, in.n, outer, inner);
    out = Line();
    if (fit.scale <= 0) {
        return;
    }
    out.n = in.n;
    for (int i = 0; i < in.n; ++i) {
        const float x = (q[i].x - q[0].x) * fit.scale, y = (q[i].y - q[0].y) * fit.scale;
        out.x[i] = static_cast<int16_t>(lroundf((x * fit.c - y * fit.s) * 128));
        out.y[i] = static_cast<int16_t>(lroundf((x * fit.s + y * fit.c - outer) * 128));
    }
}

void sampleTrack(Track &out)
{
    out.n = 0;
    constexpr int kPoints = 250;
    for (int i = 0; i <= kPoints; ++i) {
        const float u = i * kTau / kPoints;
        const float x = 640 * (1 - cosf(u)) + 110 * sinf(3 * u) - 45 * sinf(5 * u);
        const float y = 430 * sinf(u) + 120 * (cosf(2 * u) - 1) + 60 * sinf(4 * u);
        out.p[out.n++] = {static_cast<int16_t>(x * 2), static_cast<int16_t>(y * 2), static_cast<uint16_t>(i * 6)};
    }
}

} // namespace Five
