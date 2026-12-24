#include "gui/Canvas.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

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
    const char *p = c ? std::strchr(font.chars, c) : nullptr;
    return p ? &font.glyphs[p - font.chars] : nullptr;
}

struct Extent { int left = 1 << 20, right = -(1 << 20), top = 1 << 20, bottom = -(1 << 20); };

Extent inkOf(const char *s, const Font &font)
{
    Extent e;
    int pen = 0;
    for (; *s; ++s) {
        if (const Glyph *g = glyphOf(font, *s)) {
            if (g->w) {
                const int x = ((pen + 4) >> 3) + g->dx;
                e.left = std::min(e.left, x);
                e.right = std::max(e.right, x + g->w);
                e.top = std::min<int>(e.top, g->dy);
                e.bottom = std::max<int>(e.bottom, g->dy + g->h);
            }
            pen += g->adv;
        }
    }
    return e;
}
}

Pt onDial(float deg, float radius)
{
    const float a = deg * 3.14159265f / 180;
    return {kCentre + radius * sinf(a), kCentre - radius * cosf(a)};
}

void Canvas::clear(uint8_t colour)
{
    std::memset(px, colour, kPixels);
}

void Canvas::band(int y0, int y1, float radius, Ink ink, int x0, int x1)
{
    for (int y = std::max(y0, 0); y < std::min(y1, kSize); ++y) {
        const float left = radius * radius - (y - kMid) * (y - kMid);
        if (left < 0) {
            continue;
        }
        const int half = static_cast<int>(sqrtf(left));
        for (int x = std::max({x0, kMid - half, 0}); x < std::min({x1, kMid + half + 1, kSize}); ++x) {
            px[y * kSize + x] = ink.at(x, y);
        }
    }
}

void Canvas::ring(float inner, float outer, Ink ink)
{
    for (int y = 0; y < kSize; ++y) {
        for (int x = 0; x < kSize; ++x) {
            const int d = (x - kMid) * (x - kMid) + (y - kMid) * (y - kMid);
            if (d > inner * inner && d <= outer * outer) {
                px[y * kSize + x] = ink.at(x, y);
            }
        }
    }
}

bool Canvas::reach(float x0, float y0, float x1, float y1, Box &box)
{
    box.x0 = std::max(0, static_cast<int>(floorf(x0)) - 1);
    box.y0 = std::max(0, static_cast<int>(floorf(y0)) - 1);
    box.x1 = std::min(kSize - 1, static_cast<int>(ceilf(x1)));
    box.y1 = std::min(kSize - 1, static_cast<int>(ceilf(y1)));
    if (box.x0 > box.x1 || box.y0 > box.y1) {
        return false;
    }
    mDirty = {std::min(mDirty.x0, box.x0), std::min(mDirty.y0, box.y0), std::max(mDirty.x1, box.x1), std::max(mDirty.y1, box.y1)};
    return true;
}

void Canvas::shape(const Pt *corner, int corners)
{
    constexpr int kMost = 8;
    struct Side { float a, b, c; } side[kMost];
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, area = 0;
    for (int i = 0; i < corners; ++i) {
        const Pt p = corner[i], q = corner[(i + 1) % corners];
        area += p.x * q.y - q.x * p.y;
        x0 = std::min(x0, p.x), x1 = std::max(x1, p.x), y0 = std::min(y0, p.y), y1 = std::max(y1, p.y);
    }
    int sides = 0;
    for (int i = 0; i < corners && sides < kMost; ++i) {
        const Pt p = corner[i], q = corner[(i + 1) % corners];
        const float dx = q.x - p.x, dy = q.y - p.y, l = sqrtf(dx * dx + dy * dy);
        if (l > .01f) {
            const float s = (area > 0 ? 1 : -1) / l;
            side[sides++] = {-dy * s, dx * s, (dy * p.x - dx * p.y) * s};   // the distance to the side, inwards
        }
    }
    Box box;
    if (!reach(x0, y0, x1, y1, box)) {
        return;
    }
    // Sixteen points in each pixel at an edge; a needle's tip is thinner than one pixel.
    for (int y = box.y0; y <= box.y1; ++y) {
        for (int x = box.x0; x <= box.x1; ++x) {
            float least = 1e9f;
            for (int i = 0; i < sides; ++i) {
                least = std::min(least, side[i].a * (x + .5f) + side[i].b * (y + .5f) + side[i].c);
            }
            if (least <= -.75f) {
                continue;
            }
            int n = 64;
            if (least < .75f) {
                n = 0;
                for (int k = 0; k < 16; ++k) {
                    const float u = x + (k % 4 + .5f) / 4, v = y + (k / 4 + .5f) / 4;
                    bool in = true;
                    for (int i = 0; i < sides && in; ++i) {
                        in = side[i].a * u + side[i].b * v + side[i].c >= 0;
                    }
                    n += in ? 4 : 0;
                }
            }
            uint8_t &m = mMask[y * kSize + x];
            m = std::max(m, static_cast<uint8_t>(n));
        }
    }
}

void Canvas::line(Pt a, Pt b, float width)
{
    const float dx = b.x - a.x, dy = b.y - a.y, l = std::max(sqrtf(dx * dx + dy * dy), 1e-6f);
    const float nx = -dy / l * width / 2, ny = dx / l * width / 2;
    const Pt p[] = {{a.x + nx, a.y + ny}, {b.x + nx, b.y + ny}, {b.x - nx, b.y - ny}, {a.x - nx, a.y - ny}};
    shape(p, 4);
}

void Canvas::disc(Pt c, float radius)
{
    Box box;
    if (!reach(c.x - radius, c.y - radius, c.x + radius, c.y + radius, box)) {
        return;
    }
    for (int y = box.y0; y <= box.y1; ++y) {
        for (int x = box.x0; x <= box.x1; ++x) {
            const float u = x + .5f - c.x, v = y + .5f - c.y, d = radius - sqrtf(u * u + v * v) + .5f;
            uint8_t &m = mMask[y * kSize + x];
            m = std::max(m, static_cast<uint8_t>(std::clamp(d, 0.f, 1.f) * 64));
        }
    }
}

void Canvas::ink(uint8_t colour, bool hard, float hole)
{
    for (int y = mDirty.y0; y <= mDirty.y1; ++y) {
        uint8_t *m = mMask + y * kSize, *p = px + y * kSize;
        for (int x = mDirty.x0; x <= mDirty.x1; ++x) {
            if (!m[x]) {
                continue;
            }
            const int k = hard ? (m[x] >= 32 ? 3 : 0) : (m[x] * 3 + 32) >> 6;
            m[x] = 0;
            if (k && (hole <= 0 || (x - kMid) * (x - kMid) + (y - kMid) * (y - kMid) > hole * hole)) {
                p[x] = blend(p[x], colour, k);
            }
        }
    }
    mDirty = Box();
}

int Canvas::width(const char *s, const Font &font)
{
    const Extent e = inkOf(s, font);
    return std::max(0, e.right - e.left);
}

void Canvas::text(const char *s, const Font &font, float x, float y, uint8_t colour)
{
    const Extent e = inkOf(s, font);
    if (e.right < e.left) {
        return;
    }
    const int left = static_cast<int>(lroundf(x - (e.right - e.left) / 2.f)) - e.left;
    const int base = static_cast<int>(lroundf(y - (e.bottom - e.top) / 2.f)) - e.top;
    int pen = 0;
    for (; *s; ++s) {
        const Glyph *g = glyphOf(font, *s);
        if (!g) {
            continue;
        }
        const int x0 = left + ((pen + 4) >> 3) + g->dx, y0 = base + g->dy;
        uint32_t at = g->at;
        for (int j = 0; j < g->h; ++j) {
            for (int i = 0; i < g->w; ++i, ++at) {
                const int k = kGlyphAlpha[at >> 2] >> ((at & 3) * 2) & 3, u = x0 + i, v = y0 + j;
                if (k && u >= 0 && u < kSize && v >= 0 && v < kSize) {
                    uint8_t &p = px[v * kSize + u];
                    p = blend(p, colour, k);
                }
            }
        }
        pen += g->adv;
    }
}
