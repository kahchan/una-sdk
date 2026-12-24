#include "gui/Dial.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "gui/Glyphs.hpp"

// The ring is the whole session: angle = elapsed / length. The numerals count the minutes left, so the hand points at the
// time left. Nothing on the dial may give away a burst that has not started.

namespace {

using namespace Ambush;

// Each length divides into at most 7 whole numerals.
uint16_t numeralStep(uint16_t minutes)
{
    for (uint16_t s : {1, 2, 3, 5, 10, 15, 20, 30}) {
        if (minutes % s == 0 && minutes / s <= 7) return s;
    }
    return 60;
}

// Channel levels 0..3, the panel's own steps.
struct Colour { uint8_t r, g, b; };
constexpr Colour kBlack{0, 0, 0}, kWhite{3, 3, 3}, kGrey{2, 2, 2}, kRed{3, 0, 0}, kOrange{3, 2, 0}, kYellow{3, 3, 0},
    kCream{3, 3, 2}, kCobalt{0, 1, 2}, kSky{1, 2, 3}, kIce{2, 3, 3};

constexpr int   kC = 120;              // the centre is the middle of pixel 120
constexpr float kDisc = 58, kDiscLong = 54, kDiscEnd = 76, kRingIn = 88, kRingOut = 109, kNumeralR = 73.5f;
constexpr float kMinMark = 2.4f;       // degrees: the shortest burst must stay visible
constexpr uint32_t kFrame = 300;       // seconds: above 60 minutes the marks are frames of this length
constexpr float kRad = 0.017453293f;

uint16_t *sOut;

uint16_t pack(Colour c)
{
    static const uint8_t k5[4] = {0, 10, 21, 31}, k6[4] = {0, 21, 42, 63};
    return static_cast<uint16_t>(k5[c.r] << 11 | k6[c.g] << 5 | k5[c.b]);
}

Colour at(int x, int y)
{
    const uint16_t p = sOut[y * kDialSize + x];
    return {static_cast<uint8_t>(p >> 14), static_cast<uint8_t>(p >> 9 & 3), static_cast<uint8_t>(p >> 3 & 3)};
}

void set(int x, int y, Colour c)
{
    if (x >= 0 && x < kDialSize && y >= 0 && y < kDialSize) {
        sOut[y * kDialSize + x] = pack(c);
    }
}

// alpha 0..3
void blend(int x, int y, Colour c, int alpha)
{
    if (alpha <= 0 || x < 0 || x >= kDialSize || y < 0 || y >= kDialSize) {
        return;
    }
    const Colour b = at(x, y);
    auto mix = [alpha](int from, int to) { return static_cast<uint8_t>((from * (3 - alpha) + to * alpha + 1) / 3); };
    set(x, y, {mix(b.r, c.r), mix(b.g, c.g), mix(b.b, c.b)});
}

// A flat extra colour: `quarters` of b among a, as 4x4 Bayer dots.
Colour tint(Colour a, Colour b, int quarters, int x, int y)
{
    static const uint8_t kBayer[4][4] = {{0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}};
    return kBayer[y & 3][x & 3] < quarters * 4 ? b : a;
}

int coverage(float half, float dist)   // of a pixel by an edge `half` from the middle of a stroke
{
    return static_cast<int>(std::lround(std::clamp(half + 0.5f - dist, 0.f, 1.f) * 3));
}

struct Point { float x, y; };   // from the centre, y up
Point polar(float deg, float r) { return {r * std::sin(deg * kRad), r * std::cos(deg * kRad)}; }

// A stroke along a radius from r0 to r1. Hard edges when `solid`, else blended.
void spoke(float deg, float r0, float r1, float width, Colour c, bool solid)
{
    const Point u = polar(deg, 1), a = polar(deg, r0), b = polar(deg, r1);
    const int pad = static_cast<int>(width) + 1;
    const int x0 = static_cast<int>(std::min(a.x, b.x)) - pad, x1 = static_cast<int>(std::max(a.x, b.x)) + pad;
    const int y0 = static_cast<int>(std::min(a.y, b.y)) - pad, y1 = static_cast<int>(std::max(a.y, b.y)) + pad;
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) {
            const float along = x * u.x + y * u.y, across = std::fabs(x * u.y - y * u.x);
            const float mid = (r0 + r1) / 2;
            int alpha = std::min(coverage(width / 2, across), coverage((r1 - r0) / 2, std::fabs(along - mid)));
            if (solid) {
                alpha = alpha >= 2 ? 3 : 0;
            }
            blend(kC + x, kC - y, c, alpha);
        }
    }
}

void disc(float cx, float cy, float r, Colour c)
{
    const int pad = static_cast<int>(r) + 2;
    for (int y = static_cast<int>(cy) - pad; y <= static_cast<int>(cy) + pad; ++y) {
        for (int x = static_cast<int>(cx) - pad; x <= static_cast<int>(cx) + pad; ++x) {
            blend(x, y, c, coverage(r, std::hypot(x - cx, y - cy)));
        }
    }
}

void sprite(const Glyph &g, int x, int y, Colour c)
{
    uint32_t at = g.at;
    for (int j = 0; j < g.h; ++j) {
        for (int i = 0; i < g.w; ++i, ++at) {
            blend(x + i, y + j, c, kGlyphAlpha[at / 4] >> at % 4 * 2 & 3);
        }
    }
}

// Centred on its ink. `tabular` gives every digit the same width, so that a running clock does not shake.
void text(const GlyphFont &font, const char *str, float cx, float cy, Colour c, bool tabular)
{
    static const Glyph kSpace = {0, 0, 0, 0, 0, 4};
    const Glyph *g[16];
    int n = 0, wide = 0;
    for (; *str && n < 16; ++str) {
        g[n++] = *str == ' ' ? &kSpace : &font.glyphs[std::strchr(font.chars, *str) - font.chars];
    }
    for (int i = 0; i < 10; ++i) {
        wide = std::max<int>(wide, font.glyphs[i].adv);
    }
    auto isDigit = [&font](const Glyph *p) { return p >= font.glyphs && p < font.glyphs + 10; };
    auto cell = [&](const Glyph *p) { return tabular && isDigit(p) ? wide : p->adv; };
    int width = 0, top = 127, bottom = -127;
    for (int i = 0; i < n; ++i) {
        width += cell(g[i]);
        top = std::min<int>(top, g[i]->dy);
        bottom = std::max<int>(bottom, g[i]->dy + g[i]->h);
    }
    int pen = static_cast<int>(std::lround(cx - width / 2.f));
    const int base = static_cast<int>(std::lround(cy - (top + bottom) / 2.f));
    for (int i = 0; i < n; ++i) {
        const int inset = tabular && isDigit(g[i]) ? (wide - g[i]->w) / 2 : g[i]->dx;
        sprite(*g[i], pen + inset, base + g[i]->dy, c);
        pen += cell(g[i]);
    }
}

void word(Word w, float cy, Colour c)
{
    const Glyph &g = kWords[w];
    sprite(g, static_cast<int>(std::lround(120.5f - g.w / 2.f)), static_cast<int>(std::lround(cy - g.h / 2.f)), c);
}

enum Mark { PLUS, MINUS, PLAY, STOP, CLOSE };

// What the button next to it does; at the button's own angle, as on Shuttle.
void badge(float deg, Mark mark)
{
    const Point p = polar(deg, 98.5f);
    const int cx = kC + static_cast<int>(std::lround(p.x)), cy = kC - static_cast<int>(std::lround(p.y));
    disc(cx, cy, 12.5f, kWhite);
    disc(cx, cy, 11, kBlack);
    for (int y = -5; y <= 5; ++y) {
        for (int x = -5; x <= 5; ++x) {
            const int ax = std::abs(x), ay = std::abs(y);
            const bool on = mark == PLUS    ? ax <= 1 || ay <= 1
                            : mark == MINUS ? ay <= 1
                            : mark == PLAY  ? x >= -3 && (x + 3) <= (5 - ay) * 8 / 5
                            : mark == STOP  ? ax <= 4 && ay <= 4
                                            : std::abs(ax - ay) <= 1 && ax <= 4 && ay <= 4;
            if (on) {
                set(cx + x, cy + y, kWhite);
            }
        }
    }
}

enum Ink : uint8_t { CLEAR, FULL, HOLLOW };

// What the marks of the bursts so far are at a pixel. A missed burst is an outline: its middle is HOLLOW.
Ink markAt(const DialView &v, const Plan &plan, uint32_t bursts, float nowDeg, float r, float deg)
{
    if (r <= kRingIn || r > kRingOut || deg >= nowDeg) {
        return CLEAR;
    }
    const float perSec = 360.f / plan.total(), px = kRad * r;   // px: pixels in a degree
    if (plan.minutes <= 60) {
        for (uint32_t i = 0; i < bursts; ++i) {
            const float from = plan.bursts[i].at * perSec;
            const float to = std::min({std::max(plan.bursts[i].end() * perSec, from + kMinMark), nowDeg, plan.coolAt() * perSec});
            if (deg >= from && deg <= to) {
                const float edge = std::min({r - kRingIn, kRingOut - r, (deg - from) * px, (to - deg) * px});
                return edge >= 2 && isMissed(v.missed, i) ? HOLLOW : FULL;
            }
        }
        return CLEAR;
    }
    // At their true size these marks blur into a barcode, and a missed one is too thin to be hollow. So each 5 minutes with a
    // burst is one frame, and the share of its bursts that were missed is hollow, from the outside.
    const uint32_t frame = static_cast<uint32_t>(deg / perSec) / kFrame;
    uint32_t in = 0, missed = 0;
    for (uint32_t i = 0; i < bursts; ++i) {
        if (plan.bursts[i].at / kFrame == frame) {
            ++in;
            missed += isMissed(v.missed, i);
        }
    }
    const float from = frame * kFrame * perSec, to = from + kFrame * perSec;
    const float side = std::min(deg - from, to - deg) * px - .7f;
    if (!in || side < 0) {
        return CLEAR;
    }
    const float edge = std::min({r - kRingIn, kRingOut - r, side});
    return edge >= 2 && kRingOut - r < (kRingOut - kRingIn) * missed / in ? HOLLOW : FULL;
}

// The time left, as large as it fits: one of three fonts by its length.
void clock(const GlyphFont *const (&fonts)[3], uint32_t sec, float cy, Colour c)
{
    const unsigned h = sec / 3600, m = sec / 60 % 60, r = sec % 60;
    char s[16];
    if (h) {
        std::snprintf(s, sizeof s, "%u:%02u:%02u", h, m, r);
    } else {
        std::snprintf(s, sizeof s, "%u:%02u", m, r);
    }
    text(*fonts[h ? 2 : m >= 10], s, 120.5f, cy, c, true);
}

constexpr const GlyphFont *kHard[] = {&kHard1, &kHard2, &kHard3}, *kAlone[] = {&kAlone1, &kAlone2, &kAlone3},
                          *kWorded[] = {&kWorded1, &kWorded2, &kWorded3};

} // namespace

void paintDial(const DialView &v, const Plan &plan, uint16_t *out)
{
    using S = Session;
    sOut = out;
    const uint32_t minutes = plan.minutes, total = plan.total(), warm = warmUp(minutes), coolAt = plan.coolAt();
    const bool setup = v.state == S::SETUP, intro = setup && v.intro, done = v.state == S::DONE;
    const uint32_t now = setup ? 0 : std::min(v.sec, total);
    const float perSec = 360.f / total;
    const Phase phase = plan.phase(now);

    // One colour for the hand, the disc and the rim. Black: the clock does not run.
    const Colour colour = v.state != S::RUNNING ? kBlack : phase == WARM ? kOrange : phase == HARD ? kRed : phase == COOL ? kSky : kCobalt;
    // A burst fills the whole inside of the ring: red and cobalt are equally bright on the panel, so colour alone does not say go.
    const bool go = v.state == S::RUNNING && phase == HARD;
    const bool darkInk = colour.g == 2;   // orange and sky
    const Colour ink = darkInk ? kBlack : kWhite;

    const uint32_t bursts = setup ? 0 : plan.started(now);
    const float turn = setup ? v.turn : 0;
    const uint32_t step = numeralStep(minutes), tick = minutes > 60 ? 5 : 1;
    const float tickDeg = tick * 60 * perSec;
    const float warmDeg = warm * perSec, coolDeg = coolAt * perSec, nowDeg = now * perSec;
    for (int y = 0; y < kDialSize; ++y) {
        for (int x = 0; x < kDialSize; ++x) {
            const int dx = x - kC, dy = kC - y;
            const float r = std::sqrt(static_cast<float>(dx * dx + dy * dy));
            Colour c = kWhite;
            if (std::hypot(x - 119.5f, y - 119.5f) > 119) {
                c = kBlack;
            } else if (r > 115.5f) {
                c = colour;
            } else if (r > 114.2f) {
                c = kBlack;
            } else if (r > kRingOut + 1) {
                c = kWhite;
            } else if (r > kRingOut || (r > kRingIn - 1 && r <= kRingIn)) {
                c = kBlack;
            } else if (r > kRingIn) {
                float deg = std::atan2(static_cast<float>(dx), static_cast<float>(dy)) / kRad;
                deg = std::fmod(deg - turn + 720, 360.f);
                if (deg < warmDeg) {
                    const int third = static_cast<int>(deg * 3 / warmDeg);
                    c = third == 0 ? kCream : third == 1 ? tint(kYellow, kOrange, 2, x, y) : kOrange;
                } else if (deg >= coolDeg) {
                    const int third = static_cast<int>((deg - coolDeg) * 3 / (360 - coolDeg));
                    c = third == 0 ? kSky : third == 1 ? tint(kSky, kIce, 2, x, y) : tint(kWhite, kIce, 3, x, y);
                } else if (deg < nowDeg) {
                    c = tint(kWhite, kGrey, 2, x, y);
                    if (const Ink m = markAt(v, plan, bursts, nowDeg, r, deg)) {
                        c = m == HOLLOW ? kWhite : kRed;
                    }
                }
            } else if (go) {
                c = colour;
            } else if (intro) {
                c = y == 76 || y == 77 || y == 120 || y == 121 || y == 164 || y == 165 ? kWhite
                    : y < 76 ? kOrange : y < 120 ? kCobalt : y < 164 ? kRed : kSky;
            }
            set(x, y, c);
        }
    }

    for (float deg : {0.f, warmDeg, coolDeg}) {
        spoke(deg + turn, kRingIn - .5f, kRingOut + .5f, 1.8f, kBlack, false);
    }
    for (uint32_t m = 0; m < minutes; m += tick) {
        const bool numbered = m % step == 0;
        spoke(turn - (m / static_cast<float>(tick)) * tickDeg, 110, numbered ? 114.5f : 113.5f, numbered ? 3.4f : 1.5f, kBlack, false);
    }
    for (uint32_t m = 0; m < minutes && !go && !intro && !done; m += step) {
        const float deg = 360 - m * 60 * perSec;
        if (m == 0 || deg >= 25) {
            char s[8];
            std::snprintf(s, sizeof s, "%u", static_cast<unsigned>(m));
            const Point p = polar(deg + turn, m < 100 ? kNumeralR : kNumeralR - 3);   // three digits would touch the ring
            text(kNumeral, s, 120.5f + p.x, 120.5f - p.y, kBlack, false);
        }
    }

    if (!setup && !done) {
        // Red on cobalt vanishes on the real panel, so the hand always has an edge.
        const float inner = go ? kRingIn - 1.5f : 50;
        spoke(nowDeg, inner, 109, 9, ink, true);
        spoke(nowDeg, inner, 109, 5, go ? kBlack : colour, false);   // a burst's own mark is red too
    }
    if (!go && !intro) {
        disc(kC, kC, done ? kDiscEnd : minutes > 100 ? kDiscLong : kDisc, colour);   // long: room for three-digit numerals
    }

    char s[16];
    if (intro) {   // what the colours mean, once: a run has no words
        word(WORD_WARM_UP, 58, kBlack);
        word(WORD_EASY, 91, kWhite);
        word(WORD_TWO_BUZZES, 110, kWhite);
        word(WORD_GO, 135, kWhite);
        word(WORD_ONE_BUZZ, 154, kWhite);
        word(WORD_COOL_DOWN, 181, kBlack);
        badge(45, PLAY);
        badge(135, CLOSE);
        return;
    }
    if (setup) {
        std::snprintf(s, sizeof s, "%u", static_cast<unsigned>(minutes));
        text(kWorded1, s, 120.5f, 113, ink, false);
        word(WORD_MINUTES, 146, ink);
        badge(315, PLUS);
        badge(225, MINUS);
        badge(45, PLAY);
        badge(135, CLOSE);
        return;
    }
    const uint32_t left = total - now;
    if (done) {
        uint32_t hits = v.judged;
        for (uint32_t i = 0; i < bursts; ++i) {
            hits -= isMissed(v.missed, i);
        }
        if (v.judged) {
            std::snprintf(s, sizeof s, "%u o %u h", static_cast<unsigned>(hits), v.judged);
        } else {
            std::snprintf(s, sizeof s, "%u %c", static_cast<unsigned>(bursts), bursts == 1 ? 'b' : 'B');
        }
        text(kHits, s, 120.5f, 80, kWhite, false);
        clock(kAlone, plan.hardSecs(now), 121, kWhite);
        word(WORD_HARD, 160, kWhite);
        badge(45, PLAY);
        badge(135, CLOSE);
    } else if (v.state == S::PAUSED) {
        clock(kWorded, left, 113, ink);
        word(WORD_PAUSED, 146, ink);
        badge(45, PLAY);
        badge(135, STOP);
    } else {
        // No word in a run: the time takes the space, and only a burst fills the ring.
        clock(go ? kHard : kAlone, left, 120.5f, ink);
    }
}
