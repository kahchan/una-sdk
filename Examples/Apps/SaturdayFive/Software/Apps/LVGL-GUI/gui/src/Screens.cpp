#include "gui/Screens.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <iterator>

#include "Qr.hpp"

using Five::Line;
using Five::Pt;

namespace {
constexpr float kOpen = 60, kBack = 120, kDown = 240, kUp = 300;   // where the buttons are, in degrees
constexpr float kRimOut = 117, kRimIn[] = {88, 99, 106};
constexpr int   kFigures = 60;                                     // times the course goes round the rim

struct Text {
    char s[24];
    const char *operator*() const { return s; }
};

Text clock(uint32_t secs)
{
    Text t;
    std::snprintf(t.s, sizeof t.s, "%u:%02u", static_cast<unsigned>(secs / 60), static_cast<unsigned>(secs % 60));
    return t;
}

Text kilometres(float km)
{
    Text t;
    const unsigned tenths = static_cast<unsigned>(km * 10);   // never round up: 4.99 is not 5.0
    std::snprintf(t.s, sizeof t.s, "%u.%u km", tenths / 10, tenths % 10);
    return t;
}

Text dayMonth(Five::Date d, const char *more = "")
{
    static const char *const kMonth[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
    Text t;
    std::snprintf(t.s, sizeof t.s, "%u %s%s%s", d.day, kMonth[(d.month + 11) % 12], *more ? ", " : "", more);
    return t;
}
}

Screens::Screens(uint8_t *pixels) : canvas(pixels)
{
    static Five::Track track;
    static Five::Calm calm;
    Five::sampleTrack(track);
    calm.set(track);
    Five::lineFor(calm, Five::fitCourse(calm), mSample);
}

void Screens::setAlbum(const Album &album)
{
    mAlbum = album;
    mSkip = -2;
}

void Screens::setCourse(const Line *line)
{
    mCourse = line;
    std::fill(std::begin(mHasRim), std::end(mHasRim), false);
}

void Screens::paint(const View &v)
{
    if (v.scene != Scene::INTRO) {
        mDrawn = -1;
    }
    switch (v.scene) {
        case Scene::INTRO:    intro(v); break;
        case Scene::EMPTY:    empty(v); break;
        case Scene::HOME:     home(v); break;
        case Scene::WEEK:
        case Scene::KEPT:     week(v); break;
        case Scene::FINDING:
            canvas.clear(kWhite);
            rim(WIDE, v.play * 360, kBlue, 0);
            canvas.text("Finding", kMid, 118, kText32, kBlack);
            canvas.text("GPS", kMid, 150, kText32, kBlack);
            key(kBack, "", true);
            break;
        case Scene::NO_FIX:
            slip("No GPS yet", "Try open sky");
            key(kOpen, "Start", true);
            key(kBack, "Wait", true);
            break;
        case Scene::READY:    ready(v); break;
        case Scene::RUN:      run(v); break;
        case Scene::SPLIT:    split(v); break;
        case Scene::STOP:
            slip("Stop here?", *clock(v.secs));
            key(kOpen, "Stop", true);
            key(kBack, "Go on", true);
            break;
        case Scene::ASK:
            slip("Full 5 km?", *clock(v.secs));
            key(kOpen, "Yes", true);
            key(kDown, "No", true);
            key(kBack, "Go on", true);
            break;
        case Scene::SHORT:
            slip(*kilometres(v.km), *clock(v.secs));
            key(kOpen, "Keep", true);
            key(kDown, "Bin", true);
            key(kBack, "Go on", true);
            break;
        case Scene::DONE:     done(v); break;
        case Scene::INK:      inking(v); break;
        case Scene::CODE:     code(v); break;
        case Scene::NO_ID:
            slip("Add your ID", "in the app");
            key(kOpen, "Here", true);
            key(kBack, "Later", true);
            break;
        case Scene::ENTER_ID: enterId(v); break;
    }
    // The glass is round.
    for (int y = 0; y < kSize; ++y) {
        const float dy = y + .5f - kMid;
        const int half = static_cast<int>(sqrtf(std::max(0.f, 119.f * 119 - dy * dy)) + .5f);
        std::memset(canvas.px + y * kSize, kBlack, 120 - half);
        std::memset(canvas.px + y * kSize + 120 + half, kBlack, 120 - half);
    }
}

// --- parts ---

void Screens::mark(float deg)
{
    canvas.arc(deg - 9, deg + 9, 115.5f, 8, kWhite);
    canvas.arc(deg - 8, deg + 8, 116, 5, kBlack);
}

// The mark by a button that works, and the word for what it does. halo: clear the engraving under the mark.
void Screens::key(float deg, const char *word, bool halo, uint8_t colour)
{
    if (halo) {
        canvas.arc(deg - 10, deg + 10, 114, 10, kWhite);
    }
    mark(deg);
    const bool right = deg < 180;
    canvas.text(word, right ? 201 : 39, deg == kOpen || deg == kUp ? 68 : 188, kText22, colour, right ? Align::RIGHT : Align::LEFT);
}

void Screens::rim(RimSize size, float deg, uint8_t inside, uint8_t outside)
{
    const float in = kRimIn[size];
    if (!mHasRim[size]) {
        Line figure;
        Five::refit(mCourse && mCourse->n > 1 ? *mCourse : mSample, kRimOut, in, figure);
        mWork.clear();
        for (int i = 0; i < kFigures; ++i) {
            mWork.add(canvas, figure, i * 360.f / kFigures);
        }
        mRim[size].take(mWork, &Density::any);
        mHasRim[size] = true;
    }
    const Sector sector(deg);
    const float in2 = (in - 1) * (in - 1);
    for (int y = 0; y < kSize; ++y) {
        const float v = y + .5f - kMid;
        for (int x = 0; x < kSize; ++x) {
            const int k = y * kSize + x;
            const float u = x + .5f - kMid;
            if (u * u + v * v < in2 || !mRim[size].has(k)) {
                continue;
            }
            const uint8_t ink = deg > 0 && sector.has(u, v) ? inside : outside;
            if (ink) {
                canvas.px[k] = ink;
            } else if ((x + y) % 3 == 0) {
                canvas.px[k] = kPale;
            }
        }
    }
    canvas.arc(0, 360, in - 2, 1.6f, kBlack);
    canvas.arc(0, 360, in - 5, .8f, kGrey);
}

// A paper slip for a question; the answers stand beside their buttons.
void Screens::slip(const char *line1, const char *line2)
{
    canvas.clear(kWhite);
    rim(WIDE, 360, kPale, kPale);
    canvas.box(0, 44, kSize, 200, kWhite);
    canvas.line({0, 82}, {240, 82}, 1.6f, kBlack);
    canvas.line({0, 158}, {240, 158}, 1.6f, kBlack);
    canvas.text(line1, kMid, 116, kText32, kBlack);
    canvas.text(line2, kMid, 148, kText28, kBlack);
}

// The ruled figure box of a banknote.
void Screens::plate(int x0, int y0, int x1, int y1)
{
    canvas.box(x0, y0, x1, y1, kNavy);
    for (int y = y0 + 1; y < y1 - 1; ++y) {
        if (y % 2) {
            canvas.box(x0 + 1, y, x1 - 1, y + 1, kBlue);
        }
    }
}

// Gets the year ready for mRose to paint.
void Screens::rosette(int skip)
{
    if (mSkip != skip) {
        mRose.build(canvas, mWork, mAlbum.week, mAlbum.count, mAlbum.pencil, skip);
        mSkip = skip;
    }
}

void Screens::chosen(const View &v)
{
    const Line *line = mAlbum.week[v.week];
    const float deg = v.week * 360.f / mAlbum.count;
    if (line && line->n > 1) {
        strokeLine(canvas, *line, deg, 0, line->n, 5, false);
        canvas.ink(kWhite);
        strokeLine(canvas, *line, deg, 0, line->n, 2.4f, true);
        canvas.ink(kBlue);
    }
    canvas.line(onDial(deg, 105), onDial(deg, 112), 5, kBlue);
}

void Screens::centre(const View &v, bool withAct)
{
    canvas.text(*clock(v.secs), kMid, withAct ? 118 : 125, kTime35, kBlack);
    canvas.text(*dayMonth(v.date), kMid, withAct ? 139 : 147, kText17, kBlack);
    if (withAct) {
        canvas.text(v.act, kMid, 163, kText22, kBlue);
    }
}

// --- screens ---

void Screens::intro(const View &v)
{
    const float p = v.play;
    constexpr int kLines = 52;
    const int last = p < .25f ? 0 : std::min(kLines - 1, 1 + static_cast<int>((p - .25f) / .5f * (kLines - 1)));
    if (mDrawn > last || mDrawn < 0) {
        mWork.clear();
        mDrawn = 0;
        mWork.add(canvas, mSample, 0);
    }
    while (mDrawn < last) {
        mWork.add(canvas, mSample, ++mDrawn * 360.f / kLines);
    }
    canvas.clear(kWhite);
    if (last) {
        static constexpr uint8_t kRamp[] = {kWhite, kPale, kGrey};
        for (int k = 0; k < kPixels; ++k) {
            canvas.px[k] = kRamp[mWork.level(k)];
        }
    }
    canvas.arc(0, 360, 104.5f, .8f, kGrey);
    canvas.arc(0, 360, Five::kRoseIn - 1.5f, .8f, kGrey);
    for (int pass = 0; pass < 2; ++pass) {
        for (int i = 0; i < kLines; ++i) {
            if ((i <= last) == (pass == 1)) {
                canvas.stroke(onDial(i * 360.f / kLines, 107), onDial(i * 360.f / kLines, 111.5f), 2);
            }
        }
        canvas.ink(pass ? kBlack : kPale);
    }
    if (p < .97f) {
        const float deg = last * 360.f / kLines, to = mSample.n * std::min(1.f, p / .2f);
        strokeLine(canvas, mSample, deg, 0, to, 5, false);
        canvas.ink(kWhite);
        strokeLine(canvas, mSample, deg, 0, to, 2.4f, false);
        canvas.ink(kBlue);
    }
    canvas.text(p < .25f ? "Run" : p < .75f ? "every" : "to fill", kMid, 115, kText22, kBlack);
    canvas.text(p < .25f ? "5 km" : p < .75f ? "Saturday" : "the year", kMid, 140, kText22, kBlack);
    mark(kOpen);
}

void Screens::empty(const View &v)
{
    canvas.clear(kWhite);
    canvas.arc(0, 360, 104.5f, .8f, kGrey);
    for (int i = 0; i < mAlbum.count; ++i) {
        const float deg = i * 360.f / mAlbum.count;
        canvas.stroke(onDial(deg, 107), onDial(deg, 111.5f), 2);
    }
    canvas.ink(kPale);
    canvas.text("First", kMid, 116, kText32, kBlack);
    canvas.text("Saturday", kMid, 151, kText32, kBlack);
    key(kOpen, "Start");
    key(kDown, "My ID");
    if (v.hasKept) {
        key(kUp, "Kept");
    }
    mark(kBack);
}

void Screens::home(const View &v)
{
    rosette(-1);
    mRose.paint(canvas);
    if (v.week >= 0) {
        chosen(v);
    }
    mark(kOpen);
    mark(kBack);
    if (v.canStep) {
        mark(kUp);
        mark(kDown);
    }
    centre(v, true);
}

// One Saturday, north up; the line is darker where the run was faster.
void Screens::week(const View &v)
{
    canvas.clear(kWhite);
    if (v.track && v.track->n > 1) {
        const Five::TrackPt *p = v.track->p;
        const int n = v.track->n;
        int16_t x0 = p[0].x, x1 = x0, y0 = p[0].y, y1 = y0;
        for (int i = 1; i < n; ++i) {
            x0 = std::min(x0, p[i].x);
            x1 = std::max(x1, p[i].x);
            y0 = std::min(y0, p[i].y);
            y1 = std::max(y1, p[i].y);
        }
        const float s = std::min(150.f / std::max(1, x1 - x0), 92.f / std::max(1, y1 - y0));
        const auto at = [&](int i) { return Pt{kMid + (p[i].x - (x0 + x1) / 2.f) * s, 78 - (p[i].y - (y0 + y1) / 2.f) * s}; };
        constexpr int kAround = 6;   // points to each side in the speed: one point is only a few seconds
        float total = 0;
        for (int i = 1; i < n; ++i) {
            total += Five::distance(p[i - 1].at(), p[i].at());
        }
        const float mean = total / std::max(1.f, p[n - 1].secs() - p[0].secs());
        Pt from = at(0);
        for (int i = 1; i < n; ++i) {
            const Pt to = at(i);
            if (Five::distance(from, to) < 1.5f && i < n - 1) {
                continue;
            }
            float d = 0;
            const int a = std::max(0, i - kAround), b = std::min(n - 1, i + kAround);
            for (int j = a + 1; j <= b; ++j) {
                d += Five::distance(p[j - 1].at(), p[j].at());
            }
            const float speed = d / std::max(1.f, p[b].secs() - p[a].secs());
            const float pace = std::clamp(.5f + (speed / std::max(mean, .1f) - 1) * 3, 0.f, 1.f);
            canvas.stroke(from, to, 3 + 2 * pace);
            canvas.inkShade(p[i].est() ? -1 : .6f + pace * 2.4f);
            from = to;
        }
        canvas.dot(at(0), 13, kWhite);
        canvas.dot(at(0), 9, kBlue);
    }
    rim(THIN, 360, kPale, kPale);
    const float up = v.scene == Scene::KEPT ? 9 : 0;   // room for one more line
    canvas.line({40, 140 - up}, {200, 140 - up}, 1.6f, kBlack);
    canvas.line({44, 143 - up}, {196, 143 - up}, .8f, kGrey);
    canvas.text(*clock(v.secs), kMid, 177 - up, kTime38, kBlack);
    canvas.text(*dayMonth(v.date, v.title), kMid, 198 - up, kText17, kBlack);
    if (v.scene == Scene::KEPT) {
        canvas.text("Not inked", kMid, 207, kText17, kGrey);
    }
    if (v.canStep) {
        mark(kUp);
        mark(kDown);
    }
    mark(kBack);
}

void Screens::ready(const View &v)
{
    canvas.clear(kWhite);
    rim(THIN, 360, kPale, kPale);
    canvas.text(v.title, kMid, 46, std::strlen(v.title) < 9 ? kText22 : kText17, kBlack);
    plate(32, 80, 208, 160);
    const Row &row = v.rows[v.row];
    const bool target = !std::strcmp(row.name, "Target");
    canvas.text(row.name, kMid, 106, kText25, kWhite);
    canvas.text(row.secs ? *clock(row.secs) : "5 km", kMid, 149, kTime42, kWhite);
    for (int i = 0; i < v.rowCount; ++i) {
        const bool on = i == v.row;
        canvas.dot({kMid + (i - (v.rowCount - 1) / 2.f) * 18, 178}, on ? 10 : 6, on ? kBlack : kGrey);
    }
    if (target) {
        canvas.text("Hold to change", kMid, 203, kText17, kBlack);
    }
    key(kOpen, "Start");
    mark(kUp);
    mark(kDown);
    mark(kBack);
}

void Screens::run(const View &v)
{
    canvas.clear(kWhite);
    const float me = std::min(v.km, 5.f) * 72;
    rim(WIDE, me, kRed, 0);
    if (me > 0) {
        canvas.arc(0, me, 87, 5, kRed);
    }
    if (v.lost) {
        canvas.text("No GPS", kMid, 92, kText28, kRed);
        canvas.text(*clock(v.secs), kMid, 138, kTime42, kBlack);
        canvas.text("Clock still on", kMid, 163, kText17, kBlack);
        mark(kOpen);
        return;
    }
    for (int k = 0; k < 5; ++k) {
        const Pt q = onDial(k * 72, 102);
        const char s[] = {static_cast<char>(k ? '0' + k : '5'), 0};
        canvas.dot(q, 25, kWhite);
        canvas.text(s, q.x, q.y + 8, kText22, kBlack);
    }
    if (v.rivalKm >= 0) {
        const float a = std::min(v.rivalKm, 5.f) * 72;
        canvas.line(onDial(a, 80), onDial(a, 118), 8, kWhite);
        canvas.line(onDial(a, 80), onDial(a, 118), 4, kBlack);
    }
    canvas.line(onDial(me, 78), onDial(me, 119), 9, kWhite);
    canvas.line(onDial(me, 78), onDial(me, 119), 6, kRed);
    if (v.rivalKm < 0) {
        canvas.text(*clock(v.secs), kMid, 130, kTime42, kBlack);
        canvas.text(*kilometres(v.km), kMid, 160, kText25, kBlack);
    } else {
        canvas.text(v.gap < 0 ? "Behind" : "Ahead", kMid, 86, kText25, kBlack);
        canvas.text(*clock(std::abs(v.gap)), kMid, 138, std::abs(v.gap) < 600 ? kTime58 : kTime42, kBlack);
        canvas.text(*clock(v.secs), kMid, 169, kText28, kBlack);
    }
    mark(kOpen);
}

void Screens::split(const View &v)
{
    canvas.clear(kWhite);
    rim(WIDE, v.split * 72, kRed, 0);
    const char s[] = {static_cast<char>('0' + v.split), ' ', 'k', 'm', 0};
    canvas.text(s, kMid, 88, kText32, kBlack);
    canvas.text(*clock(v.secs), kMid, 142, v.secs < 600 ? kTime54 : kTime42, kBlack);
    canvas.text(v.note, kMid, 168, kText17, kBlack);
    mark(kOpen);
}

void Screens::done(const View &v)
{
    canvas.clear(kWhite);
    rim(MIDDLE, 360, kBlue, kBlue);
    canvas.box(0, 50, kSize, 78, kWhite);
    canvas.box(0, 180, kSize, 206, kWhite);
    static constexpr uint8_t kRules[][2] = {{50, 44}, {78, 28}, {180, 30}, {206, 48}};
    for (const auto &r : kRules) {
        canvas.line({static_cast<float>(r[1]), static_cast<float>(r[0])}, {240.f - r[1], static_cast<float>(r[0])}, 1.6f, kBlack);
    }
    canvas.text("Finished", 40, 72, kText22, kBlack, Align::LEFT);
    canvas.text(v.act, 200, 72, kText22, kBlue, Align::RIGHT);
    canvas.text(*clock(v.secs), kMid, 130, v.secs < 6000 ? kTime54 : kTime42, kBlack);
    canvas.text(v.note, kMid, *v.note2 ? 152 : 158, kText17, kBlack);
    canvas.text(v.note2, kMid, 171, kText17, kBlack);
    canvas.arc(50, 70, 114, 10, kWhite);
    mark(kOpen);
    if (v.canGoOn) {
        canvas.text("Go on", 200, 201, kText22, kBlue, Align::RIGHT);
        canvas.arc(110, 130, 114, 10, kWhite);
        mark(kBack);
    }
}

// The year fades to dots and today's route draws itself, wet red ink behind the nib and dry blue after that. Then a blue
// wave goes once round and brings the year back.
void Screens::inking(const View &v)
{
    constexpr float kDraw = 5 / 7.5f;
    const Line *line = mAlbum.week[v.week];
    rosette(v.week);
    if (v.play < kDraw && line && line->n > 1) {
        mRose.paintHushed(canvas);
        const float deg = v.week * 360.f / mAlbum.count, to = v.play / kDraw * (line->n - 1), dry = std::max(0.f, to - line->n * .18f);
        strokeLine(canvas, *line, deg, 0, to, 5, false);
        canvas.ink(kWhite);
        strokeLine(canvas, *line, deg, 0, dry, 2.4f, true);
        canvas.ink(kBlue);
        strokeLine(canvas, *line, deg, dry, to, 3.4f, true);
        canvas.ink(kRed);
        canvas.dot(pointOf(*line, deg, to), 11, kWhite);
        canvas.dot(pointOf(*line, deg, to), 8, kBlack);
    } else {
        mRose.paintWave(canvas, v.week * 360.f / mAlbum.count, (v.play - kDraw) / (1 - kDraw));
        chosen(v);
    }
    mark(kOpen);
    centre(v, false);
}

void Screens::code(const View &v)
{
    canvas.clear(kWhite);
    Five::Qr qr;
    if (qr.set(v.id)) {
        constexpr int kModule = 7, kLeft = (kSize - Five::Qr::kSize * kModule + 1) / 2;
        for (int y = 0; y < Five::Qr::kSize; ++y) {
            for (int x = 0; x < Five::Qr::kSize; ++x) {
                if (qr.at(x, y)) {
                    canvas.box(kLeft + x * kModule, kLeft + y * kModule, kLeft + (x + 1) * kModule, kLeft + (y + 1) * kModule, kBlack);
                }
            }
        }
    }
    mark(kBack);
    mark(kDown);
}

void Screens::enterId(const View &v)
{
    canvas.clear(kWhite);
    rim(THIN, 360, kPale, kPale);
    canvas.text("Your ID", kMid, 46, kText22, kBlack);
    canvas.line({36, 78}, {204, 78}, 1.6f, kBlack);
    canvas.line({36, 168}, {204, 168}, 1.6f, kBlack);
    const int n = static_cast<int>(std::strlen(v.id));
    for (int i = 0; i < n; ++i) {
        const float x = kMid + (i - (n - 1) / 2.f) * 21;
        const char here[] = {v.id[i], 0};
        const bool on = i == v.digit;
        if (on) {
            // Up counts down, as on a wheel. The dash is an empty place, and the first digit cannot be one.
            static const char kWheel[] = "0123456789-";
            const int size = i > 1 ? 11 : 10, at = static_cast<int>(std::strchr(kWheel, v.id[i]) - kWheel) % size;
            const char before[] = {kWheel[(at + size - 1) % size], 0}, after[] = {kWheel[(at + 1) % size], 0};
            plate(static_cast<int>(x) - 11, 101, static_cast<int>(x) + 12, 145);
            canvas.text(before, x, 96, kText17, kGrey);
            canvas.text(after, x, 161, kText17, kGrey);
        }
        canvas.text(here, x, 133, kText28, on ? kWhite : v.id[i] == '-' ? kPale : kRed);
    }
    const bool more = v.digit < n - 1 && v.id[v.digit] != '-';
    key(kOpen, more ? "Next" : "Save");
    mark(kUp);
    mark(kDown);
    mark(kBack);
}
