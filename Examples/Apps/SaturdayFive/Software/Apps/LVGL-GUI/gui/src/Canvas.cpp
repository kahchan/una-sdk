#include "gui/Canvas.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

using Five::Pt;

namespace {
// One channel of `under` with a third, two thirds or all of `over` on it, as the 4 levels of the panel allow.
constexpr uint8_t blend(uint8_t under, uint8_t over, int thirds)
{
    uint8_t out = 0;
    for (int s = 0; s < 6; s += 2) {
        const int u = under >> s & 3, o = over >> s & 3;
        out |= static_cast<uint8_t>((2 * (u * (3 - thirds) + o * thirds) + 3) / 6) << s;
    }
    return out;
}

const Glyph *glyphOf(const Font &font, char c)
{
    const char *p = std::strchr(font.chars, c);
    return p && c ? &font.glyphs[p - font.chars] : nullptr;
}
}

Pt onDial(float deg, float radius)
{
    const float a = deg * kTurn / 360;
    return {kMid + radius * sinf(a), kMid - radius * cosf(a)};
}

Sector::Sector(float deg)
    : mX(sinf(deg * kTurn / 360)), mY(-cosf(deg * kTurn / 360)), mWide(deg > 180), mAll(deg >= 360)
{
}

void Canvas::clear(uint8_t colour)
{
    std::memset(px, colour, kPixels);
}

void Canvas::box(int x0, int y0, int x1, int y1, uint8_t colour)
{
    x0 = std::max(x0, 0);
    x1 = std::min(x1, kSize);
    for (int y = std::max(y0, 0); y < std::min(y1, kSize) && x0 < x1; ++y) {
        std::memset(px + y * kSize + x0, colour, x1 - x0);
    }
}

void Canvas::stroke(Pt a, Pt b, float width)
{
    const float half = width / 2 + .5f, reach = half + .5f;
    const int x0 = std::max(0, static_cast<int>(floorf(std::min(a.x, b.x) - reach))), x1 = std::min(kSize - 1, static_cast<int>(std::max(a.x, b.x) + reach));
    const int y0 = std::max(0, static_cast<int>(floorf(std::min(a.y, b.y) - reach))), y1 = std::min(kSize - 1, static_cast<int>(std::max(a.y, b.y) + reach));
    if (x0 > x1 || y0 > y1) {
        return;
    }
    const float dx = b.x - a.x, dy = b.y - a.y, inv = 1 / std::max(dx * dx + dy * dy, 1e-9f), half2 = half * half;
    const float solid = half - 1, solid2 = solid > 0 ? solid * solid : -1;
    for (int y = y0; y <= y1; ++y) {
        const float v = y + .5f - a.y;
        uint8_t *m = mMask + y * kSize;
        for (int x = x0; x <= x1; ++x) {
            const float u = x + .5f - a.x, t = std::clamp((u * dx + v * dy) * inv, 0.f, 1.f);
            const float p = u - t * dx, q = v - t * dy, d2 = p * p + q * q;
            if (d2 >= half2) {
                continue;
            }
            const uint8_t c = d2 <= solid2 ? 64 : static_cast<uint8_t>(std::min(half - sqrtf(d2), 1.f) * 64);
            m[x] = std::max(m[x], c);
        }
    }
    mDirty = {std::min(mDirty.x0, x0), std::min(mDirty.y0, y0), std::max(mDirty.x1, x1), std::max(mDirty.y1, y1)};
}

void Canvas::ink(uint8_t colour)
{
    uint8_t mix[4][64];
    for (int k = 1; k < 4; ++k) {
        for (int u = 0; u < 64; ++u) {
            mix[k][u] = blend(static_cast<uint8_t>(u), colour, k);
        }
    }
    for (int y = mDirty.y0; y <= mDirty.y1; ++y) {
        uint8_t *m = mMask + y * kSize, *p = px + y * kSize;
        for (int x = mDirty.x0; x <= mDirty.x1; ++x) {
            if (m[x]) {
                if (const int k = (m[x] * 3 + 32) >> 6) {
                    p[x] = mix[k][p[x]];
                }
                m[x] = 0;
            }
        }
    }
    mDirty = Box();
}

void Canvas::inkShade(float depth)
{
    static constexpr uint8_t kShade[] = {kPale, kSky, kBlue, kNavy};
    static constexpr uint8_t kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
    const int low = std::clamp(static_cast<int>(depth), 0, 3), part = static_cast<int>((depth - low) * 16);
    for (int y = mDirty.y0; y <= mDirty.y1; ++y) {
        uint8_t *m = mMask + y * kSize;
        for (int x = mDirty.x0; x <= mDirty.x1; ++x) {
            if (m[x] >= 32) {
                if (depth >= 0) {
                    px[y * kSize + x] = kShade[std::min(3, low + (part > kBayer[y % 4 * 4 + x % 4]))];
                } else if ((x + y) % 3 == 0) {
                    px[y * kSize + x] = kPale;
                }
            }
            m[x] = 0;
        }
    }
    mDirty = Box();
}

void Canvas::addTo(uint8_t *density)
{
    for (int y = mDirty.y0; y <= mDirty.y1; ++y) {
        uint8_t *m = mMask + y * kSize, *d = density + y * kSize;
        for (int x = mDirty.x0; x <= mDirty.x1; ++x) {
            if (m[x]) {
                d[x] = static_cast<uint8_t>(std::min(255, d[x] + m[x] / 2));
                m[x] = 0;
            }
        }
    }
    mDirty = Box();
}

void Canvas::arc(float from, float to, float radius, float width, uint8_t colour)
{
    const int n = std::max(1, static_cast<int>(ceilf((to - from) / 3)));
    Pt a = onDial(from, radius);
    for (int i = 1; i <= n; ++i) {
        const Pt b = onDial(from + (to - from) * i / n, radius);
        stroke(a, b, width);
        a = b;
    }
    ink(colour);
}

void Canvas::text(const char *s, float x, float baseline, const Font &font, uint8_t colour, Align align)
{
    int width = 0;   // in 1/8 px
    for (const char *c = s; *c; ++c) {
        if (const Glyph *g = glyphOf(font, *c)) {
            width += g->adv;
        }
    }
    int pen = static_cast<int>(lroundf(x * 8)) - (align == Align::LEFT ? 0 : align == Align::RIGHT ? width : width / 2);
    const int base = static_cast<int>(lroundf(baseline));
    uint8_t mix[4][64];
    for (int k = 0; k < 4; ++k) {
        for (int u = 0; u < 64; ++u) {
            mix[k][u] = blend(static_cast<uint8_t>(u), colour, k);
        }
    }
    for (const char *c = s; *c; ++c) {
        const Glyph *g = glyphOf(font, *c);
        if (!g) {
            continue;
        }
        const int x0 = ((pen + 4) >> 3) + g->dx, y0 = base + g->dy;
        uint32_t at = g->at;
        for (int j = 0; j < g->h; ++j) {
            for (int i = 0; i < g->w; ++i, ++at) {
                const int k = kGlyphAlpha[at >> 2] >> ((at & 3) * 2) & 3, px0 = x0 + i, py0 = y0 + j;
                if (k && px0 >= 0 && px0 < kSize && py0 >= 0 && py0 < kSize) {
                    uint8_t &p = px[py0 * kSize + px0];
                    p = mix[k][p];
                }
            }
        }
        pen += g->adv;
    }
}
