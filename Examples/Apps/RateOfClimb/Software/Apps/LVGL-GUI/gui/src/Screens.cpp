#include "gui/Screens.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "gui/Outlines.hpp"

using namespace Roc;

namespace {
constexpr uint8_t kWhite = rgb(3, 3, 3), kPale = rgb(2, 2, 2), kGrey = rgb(1, 1, 1), kBlack = 0, kRed = rgb(3, 0, 0);
constexpr uint8_t kCobalt = rgb(0, 1, 2), kSky = rgb(1, 2, 3), kIce = rgb(2, 3, 3), kAmber = rgb(3, 2, 0);
constexpr uint8_t kCream = rgb(3, 3, 2), kApricot = rgb(3, 2, 1), kCoral = rgb(3, 1, 1), kBrown = rgb(2, 1, 0), kMaroon = rgb(1, 0, 0);

constexpr float kPlate = 114.2f;             // the white inside the rim
constexpr float kDegrees = 7.5f;             // for each metre a minute
constexpr int   kLow = -4, kHigh = 25;
constexpr float angleOf(float rate) { return rate * kDegrees - 90; }

// "1,234"
struct Number {
    char s[16];
    explicit Number(uint32_t n)
    {
        if (n < 1000) {
            std::snprintf(s, sizeof s, "%u", static_cast<unsigned>(n));
        } else {
            std::snprintf(s, sizeof s, "%u,%03u", static_cast<unsigned>(n / 1000), static_cast<unsigned>(n % 1000));
        }
    }
};

constexpr uint32_t metres(uint32_t dm) { return (dm + 5) / 10; }
uint8_t planetInk(int i) { return i < kVenus ? kCobalt : i < kMars ? kBrown : kMaroon; }
constexpr const char *kWeekday[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
const char *dayName(int32_t day, int32_t now) { return day == now ? "TODAY" : kWeekday[(day % 7 + 11) % 7]; }
}

float Screens::inScale(float rate) { return std::clamp(rate, static_cast<float>(kLow), static_cast<float>(kHigh)); }

int Screens::daysIn(const Log &log, int32_t now)
{
    int n = 1;
    for (int i = 1; i < Log::kDays; ++i) {
        n = log.find(now - i) ? i + 1 : n;
    }
    return n;
}

void Screens::face(uint8_t rim, uint8_t inside)
{
    canvas.clear(rim);
    canvas.band(0, kSize, 115.5f, kBlack);
    canvas.band(0, kSize, kPlate, inside);
}

void Screens::plate(const char *title, uint8_t head)
{
    face(head, kWhite);
    canvas.ring(110, 111, head);
    canvas.band(0, 56, kPlate, head);
    canvas.text(title, std::strlen(title) < 13 ? kBold20 : kBold17, kCentre, 38, kWhite);
    for (float x : {68.f, 173.f}) {
        canvas.disc({x, 49}, 3);
        canvas.ink(kWhite);
        canvas.line({x - 2, 49}, {x + 2, 49}, 1);
        canvas.ink(head);
    }
}

// A thick piece of rim beside each button that works here. Where the rim is on its own colour, the piece turns white.
void Screens::keys(uint8_t on, uint8_t key, uint8_t edge)
{
    static constexpr struct { uint8_t bit; int x, y; } kKeys[] = {{UP, -1, -1}, {DOWN, -1, 1}, {OPEN, 1, -1}, {BACK, 1, 1}};
    const float wide = tanf(11.5f * 3.14159265f / 180), slim = tanf(9.5f * 3.14159265f / 180);
    for (const auto &k : kKeys) {
        if (!(on & k.bit)) {
            continue;
        }
        const Pt under = onDial(k.x * (k.y < 0 ? 45 : 135), 103);
        const bool same = canvas.px[static_cast<int>(under.y) * kSize + static_cast<int>(under.x)] == key;
        const uint8_t outside = same ? key : edge, inside = same ? edge : key;
        for (int y = k.y < 0 ? 0 : kMid; y < (k.y < 0 ? kMid : kSize); ++y) {
            for (int x = k.x < 0 ? 0 : kMid; x < (k.x < 0 ? kMid : kSize); ++x) {
                const int u = (x - kMid) * k.x, v = (y - kMid) * k.y, d = u * u + v * v, along = u + v, off = std::abs(u - v);
                if (d > 105.5f * 105.5f && off < along * wide) {
                    canvas.px[y * kSize + x] = d > 107.5f * 107.5f && off < along * slim ? inside : outside;
                }
            }
        }
    }
    for (int y = 0; y < kSize; ++y) {       // the glass
        for (int x = 0; x < kSize; ++x) {
            const float u = x - 119.5f, v = y - 119.5f;
            if (u * u + v * v > 119 * 119) {
                canvas.px[y * kSize + x] = kBlack;
            }
        }
    }
}

// A word for the top right button and an arrow to it. x: its right end
void Screens::hint(const char *word, float x, float y)
{
    canvas.text(word, kBold17, x - 14 - Canvas::width(word, kBold17) / 2.f, y, kCobalt);
    canvas.line({x - 9, y + 5}, {x - 2, y - 2}, 2.4f);
    const Pt head[] = {{x - 7, y - 6}, {x + 2, y - 6}, {x + 2, y + 3}};
    canvas.shape(head, 3);
    canvas.ink(kCobalt);
}

// --- the peaks ---

// Far, middle and near ground as three flat inks, coloured up to the height reached.
void Screens::hill(int i, int base, float part)
{
    const Ink inks[3][3] = {
        {{kSky, kIce, 2}, kSky, kCobalt},
        {kCream, {rgb(3, 3, 1), kAmber, 2}, kBrown},
        {kApricot, rgb(3, 1, 0), rgb(2, 0, 0)},
    };
    const Ink pale[3] = {{kWhite, kPale, 1}, {kWhite, kPale, 2}, kPale};
    const Outline &o = kOutline[i];
    const Ink *ink = inks[i < kVenus ? 0 : i < kMars ? 1 : 2];
    const float level = base - part * o.tall;
    const int x0 = kMid - kOutlineWidth / 2;
    const auto top = [&](int l, int x) { return base - o.height[l][x - x0] * o.tall / 255.f; };
    const auto ground = [&](int x, int y) {
        return x >= x0 && x < x0 + kOutlineWidth && y < base && (x - kMid) * (x - kMid) + (y - kMid) * (y - kMid) < 114 * 114 && y + .5f >= top(0, x);
    };
    for (int x = x0; x < x0 + kOutlineWidth; ++x) {
        for (int y = std::max(0, base - o.tall - 2); y < base; ++y) {
            uint8_t &p = canvas.px[y * kSize + x];
            const int d = (x - kMid) * (x - kMid) + (y - kMid) * (y - kMid);
            if (d >= 114 * 114) {
                continue;
            }
            for (int l = 2; l >= 0; --l) {
                if (y + .5f >= top(l, x)) {
                    p = (y + .5f >= level ? ink[l] : pale[l]).at(x, y);
                    break;
                }
            }
            if (y < base - 1 && ground(x, y) && (!ground(x - 1, y) || !ground(x + 1, y) || !ground(x, y - 1))) {
                p = kBlack;
            }
            if (part > 0 && part < 1 && fabsf(y + .5f - level) < 1.3f) {
                p = kRed;
            }
        }
    }
}

void Screens::flag(int i, int base, float tall)
{
    const Outline &o = kOutline[i];
    const float x = kMid - kOutlineWidth / 2 + o.summit + .5f, y = base - o.tall + 1.f;
    canvas.line({x, y + 1}, {x, y - tall}, 2.4f);
    canvas.ink(kBlack, true);
    const Pt cloth[] = {{x + 1, y - tall}, {x + 15, y - tall + 4.5f}, {x + 1, y - tall + 9}};
    canvas.shape(cloth, 3);
    canvas.ink(kRed);
}

void Screens::sky(int i, int bottom)
{
    const Ink inks[3][3] = {
        {kIce, {kIce, kWhite, 2}, kWhite},
        {kAmber, {kAmber, kCream, 2}, kCream},
        {rgb(2, 1, 1), {rgb(2, 1, 1), rgb(3, 2, 2), 2}, rgb(3, 2, 2)},
    };
    const Ink *ink = inks[i < kVenus ? 0 : i < kMars ? 1 : 2];
    canvas.band(0, 62, kPlate, ink[0]);
    canvas.band(62, 96, kPlate, ink[1]);
    canvas.band(96, bottom, kPlate, ink[2]);
}

void Screens::reached(const View &v)
{
    const int i = v.peak;
    const uint8_t ink = planetInk(i);
    face(ink, kWhite);
    sky(i, 146);
    hill(i, 146, 1);
    flag(i, 146, 22);
    canvas.band(144, 146, kPlate, kWhite);
    canvas.band(146, kSize, kPlate, ink);
    char text[24];
    std::snprintf(text, sizeof text, "%s%s M", i == kVenus ? "ABOUT " : "", Number(kPeak[i].metres).s);
    const size_t n = std::strlen(kPeak[i].name);
    canvas.text(kPeak[i].name, n < 10 ? kBold32 : n < 12 ? kBold26 : kBold22, kCentre, 168, kWhite);
    canvas.text(text, kText20, kCentre, 195, kWhite);
    canvas.text(i < kVenus ? "REACHED" : i < kMars ? "VENUS" : "MARS", kBold15, kCentre, 216, kWhite);
    keys(OPEN, kWhite, ink);
}

void Screens::peak(const View &v)
{
    const int i = v.peak;
    const uint32_t from = i ? kPeak[i - 1].metres : 0, to = kPeak[i].metres;
    const float part = v.climbed >= to ? 1 : v.climbed <= from ? 0 : static_cast<float>(v.climbed - from) / (to - from);
    face(kCobalt, kWhite);
    hill(i, 150, part);
    if (part >= 1) {
        flag(i, 150, 18);
    }
    canvas.band(150, 151, kPlate, kBlack);
    char text[24];
    if (part < 1) {
        std::snprintf(text, sizeof text, "%s M TO GO", Number(to - v.climbed).s);
    } else {
        std::snprintf(text, sizeof text, "%s%s M", i == kVenus ? "ABOUT " : "", Number(to).s);
    }
    canvas.text(kPeak[i].name, std::strlen(kPeak[i].name) < 12 ? kBold24 : kBold20, kCentre, 168, kBlack);
    canvas.text(text, kBold18, kCentre, 191, kBlack);
    if (v.lap > 1) {
        std::snprintf(text, sizeof text, "%d OF %d, LAP %u", i + 1, kPeaks, v.lap);
    } else {
        std::snprintf(text, sizeof text, "%d OF %d", i + 1, kPeaks);
    }
    canvas.text(text, kText15, kCentre, 212, kBlack);
    keys(UP | DOWN | BACK, kCobalt, kWhite);
}

// --- the dial ---

void Screens::dial(const View &v)
{
    if (!mHasDial) {
        mHasDial = true;
        face(kCobalt, kWhite);
        static const struct { int from, to; Ink ink; } kBands[] = {
            {-4, 0, {kWhite, kSky, 2}}, {0, 5, {kWhite, kCream, 2}}, {5, 10, kCream}, {10, 15, {kCream, kApricot, 2}}, {15, 20, kApricot}, {20, 25, {kApricot, kCoral, 2}},
        };
        for (int y = 0; y < kSize; ++y) {
            for (int x = 0; x < kSize; ++x) {
                const int u = x - kMid, w = kMid - y, d = u * u + w * w;
                if (d <= 87 * 87 || d > 105 * 105) {
                    continue;
                }
                float rate = (atan2f(static_cast<float>(u), static_cast<float>(w)) * 57.29578f + 90) / kDegrees;
                rate = rate > 32 ? rate - 48 : rate;
                if (rate < kLow || rate > kHigh) {
                    continue;
                }
                uint8_t &p = canvas.px[y * kSize + x];
                if (d <= 88 * 88 || d > 104 * 104) {
                    p = kBlack;
                    continue;
                }
                for (const auto &b : kBands) {
                    if (rate >= b.from && rate < b.to) {
                        p = b.ink.at(x, y);
                    }
                }
            }
        }
        for (int u = kLow; u <= kHigh; ++u) {
            const bool long_ = u % 5 == 0;
            canvas.line(onDial(angleOf(u), 104.5f), onDial(angleOf(u), long_ || u == kLow ? 87.5f : 98), long_ ? 3 : 1.15f);
        }
        canvas.ink(kBlack);
        char text[4];
        for (int u = 5; u <= 20; u += 5) {
            std::snprintf(text, sizeof text, "%d", u);
            const Pt p = onDial(angleOf(u), 71);
            canvas.text(text, kBold21, p.x, p.y, kBlack);
        }
        canvas.text("25", kBold21, 173, 125, kBlack);
        canvas.text("0", kBold21, 46, 103, kBlack);
        std::memcpy(mDial, canvas.px, kPixels);
    } else {
        std::memcpy(canvas.px, mDial, kPixels);
    }

    const bool finding = v.scene == Scene::FINDING, broken = v.scene == Scene::NO_SENSOR;
    char big[20], line[28] = "";
    const char *under = "TODAY";
    if (finding) {
        std::strcpy(big, "WAIT");
        under = "FINDING YOUR";
        std::strcpy(line, "HEIGHT");
    } else if (broken) {
        std::strcpy(big, "WAIT");
        under = "NO AIR PRESSURE";
        std::strcpy(line, "TRYING AGAIN");
    } else if (v.rising && v.lift) {
        std::strcpy(big, "LIFT?");
        under = "NOT COUNTED";
    } else if (v.rising) {
        std::snprintf(big, sizeof big, "+%s M", Number(v.gain).s);
        if (v.peak < kPeaks) {
            const uint32_t to = kPeak[v.peak].metres;
            under = kPeak[v.peak].dial;
            std::snprintf(line, sizeof line, "%s M TO GO", Number(to > v.climbed ? to - v.climbed : 0).s);
        }
    } else {
        std::snprintf(big, sizeof big, "%s M", Number(v.today).s);
    }
    canvas.text(big, std::strlen(big) < 6 ? kBold46 : std::strlen(big) < 7 || v.rising ? kBold40 : kBold32, kCentre, 157, kBlack);
    canvas.text(under, kBold19, kCentre, 191, kBlack);
    canvas.text(line, kBold17, kCentre, 211, kBlack);

    if (!finding && !broken) {
        const float a = angleOf(inScale(v.needle)) * 3.14159265f / 180, ux = sinf(a), uy = -cosf(a);
        const auto hand = [&](float r, float tail, float root, float tip) {
            const auto at = [&](float l, float s) { return Pt{kCentre + ux * l - uy * s, kCentre + uy * l + ux * s}; };
            const Pt p[] = {at(-tail, root / 2), at(r - 6, tip / 2), at(r, .2f), at(r, -.2f), at(r - 6, -tip / 2), at(-tail, -root / 2)};
            canvas.shape(p, 6);
        };
        const Pt centre = {kCentre, kCentre};
        hand(103, 15, 11, 6);
        canvas.disc(centre, 9.5f);
        canvas.ink(kWhite, true, 56);
        hand(100, 14, 8, 3.4f);
        canvas.disc(centre, 8);
        canvas.ink(v.rising && v.lift ? kPale : kRed);
        canvas.disc(centre, 3);
        canvas.ink(kWhite);
    }
    keys(finding || broken ? BACK : OPEN | BACK | DOWN, kCobalt, kWhite);
}

// --- signs ---

void Screens::first()
{
    face(kCobalt, kWhite);
    hill(0, 112, .36f);
    canvas.band(112, 113, kPlate, kBlack);
    flag(0, 112, 18);
    for (int j = 0; j < 6; ++j) {           // a flight of stairs at its foot
        canvas.band(108 - j * 4, 112, kPlate, kRed, 26 + j * 9, 80);
    }
    canvas.text("EVERY STAIR COUNTS", kBold22, kCentre, 139, kBlack);
    canvas.text("KEEP THE WATCH ON.", kText17, kCentre, 164, kBlack);
    canvas.text("IT ADDS UP BY ITSELF.", kText17, kCentre, 184, kBlack);
    hint("OK", 188, 74);
    keys(OPEN, kCobalt, kWhite);
}

void Screens::sign(const char *head, uint8_t colour, const char *big, const char *const (&line)[3], float y)
{
    plate(head, colour);
    canvas.text(big, kBold24, kCentre, y, kBlack);
    for (int i = 0; i < 3; ++i) {
        canvas.text(line[i], kText17, kCentre, y + 30 + i * 21, kBlack);
    }
}

void Screens::hold()
{
    sign("ON HOLD", kGrey, "WEATHER MOVING", {"AIR PRESSURE IS CHANGING", "FAST. CLIMBS WAIT", "UNTIL IT SETTLES."}, 128);
    canvas.disc({104, 92}, 13);
    canvas.disc({122, 84}, 17);
    canvas.disc({139, 93}, 12);
    const Pt foot[] = {{104, 92}, {139, 92}, {139, 105}, {104, 105}};
    canvas.shape(foot, 4);
    canvas.ink(kCobalt);
    keys(OPEN | BACK | DOWN, kGrey, kWhite);
}

// --- lists ---

void Screens::rows(const char *title, const Line *line, int count, int selected, int from, bool amber, const char *word, uint8_t on)
{
    plate(title, kCobalt);
    const int top = word ? 108 : 78;
    const uint8_t ink = amber ? kAmber : kCobalt;
    for (int i = 0; i < count; ++i) {
        const int y = top + i * 34;
        const bool chosen = i == selected - from;
        if (chosen) {
            canvas.band(y - 17, y + 17, 109, ink);
        } else if (i && i - 1 != selected - from) {
            canvas.band(y - 17, y - 16, 109, kPale, 37, 204);
        }
        const uint8_t colour = chosen && !amber ? kWhite : kBlack;
        canvas.text(line[i].left, kText19, 78, y, colour);
        canvas.text(line[i].right, Canvas::width(line[i].right, kBold21) > 84 ? kBold17 : kBold21, 166, y, colour);
    }
    if (word && *word) {
        hint(word, 188, 74);
    }
    keys(on, kCobalt, kWhite);
}

void Screens::days(const View &v)
{
    constexpr int kShown = 4;
    const int count = daysIn(*v.log, v.now), from = std::clamp(v.selected - kShown + 1, 0, std::max(0, count - kShown));
    Line line[kShown];
    const int n = std::min(kShown, count);
    for (int i = 0; i < n; ++i) {
        const int32_t d = v.now - from - i;
        const Day *x = v.log->find(d);
        std::snprintf(line[i].left, sizeof line[i].left, "%s", dayName(d, v.now));
        std::snprintf(line[i].right, sizeof line[i].right, "%s M", Number(metres(x ? x->dm : 0)).s);
    }
    uint32_t week = 0;
    for (int i = 0; i < count; ++i) {
        const Day *x = v.log->find(v.now - i);
        week += metres(x ? x->dm : 0);      // so that the lines add up to the head
    }
    char title[40];
    std::snprintf(title, sizeof title, "%sWEEK, %s M", week < 1000 ? "THIS " : "", Number(week).s);
    rows(title, line, n, v.selected, from, false, nullptr, count > 1 ? UP | DOWN | OPEN | BACK : OPEN | BACK);
}

void Screens::day(const View &v)
{
    constexpr int kShown = 3;
    const Day *x = v.log->find(v.day);
    char title[40];
    std::snprintf(title, sizeof title, "%s, %s M", dayName(v.day, v.now), Number(metres(x ? x->dm : 0)).s);
    const int count = x ? x->count : 0;
    if (!count) {
        sign(title, kCobalt, "NO CLIMBS", {"A CLIMB IS 2 METRES", "OR MORE, ON FOOT.", ""}, 112);
        keys(BACK, kCobalt, kWhite);
        return;
    }
    const int from = std::clamp(v.selected - kShown + 1, 0, std::max(0, count - kShown)), n = std::min(kShown, count);
    Line line[kShown];
    const auto rowAt = [&](int i) -> const Row & { return x->row[count - 1 - i]; };
    for (int i = 0; i < n; ++i) {
        const Row &r = rowAt(from + i);
        static const char *const kWord[] = {"", "OFF, ", "LIFT, ", "", "HOLD, "};
        std::snprintf(line[i].left, sizeof line[i].left, "%u:%02u", r.minute / 60u, r.minute % 60u);
        std::snprintf(line[i].right, sizeof line[i].right, "%s%s M", kWord[r.kind], Number(metres(r.dm)).s);
    }
    const Row &r = rowAt(std::min<int>(v.selected, count - 1));
    const bool held = r.kind == Row::HELD;
    rows(title, line, n, v.selected, from, !r.counts(), held ? "" : r.counts() ? "TAKE OFF" : "COUNT IT",
         static_cast<uint8_t>((count > 1 ? UP | DOWN : 0) | (held ? 0 : OPEN) | BACK));
}

void Screens::paint(const View &v)
{
    switch (v.scene) {
        case Scene::FIRST:   first(); break;
        case Scene::HOLD:    hold(); break;
        case Scene::PEAK:    peak(v); break;
        case Scene::REACHED: reached(v); break;
        case Scene::DAYS:    days(v); break;
        case Scene::DAY:     day(v); break;
        case Scene::LAP: {
            char head[16], next[24];
            std::snprintf(head, sizeof head, "LAP %u DONE", v.lap);
            std::snprintf(next, sizeof next, "LAP %u STARTS AT", v.lap + 1u);
            char kept[24];
            std::snprintf(kept, sizeof kept, "LAP %u IS KEPT.", v.lap);
            sign(head, kCobalt, "ALL 15 CLIMBED", {next, "RANGITOTO, 260 M.", kept}, 92);
            keys(OPEN, kCobalt, kWhite);
        } break;
        default: dial(v); break;
    }
}
