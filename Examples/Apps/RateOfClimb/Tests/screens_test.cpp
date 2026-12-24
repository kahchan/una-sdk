// Draws every screen: screens_test <folder>. Tests/compare.py holds them against the pictures of the design.
#include <cstdio>
#include <memory>
#include <string>
#include <vector>

#include "gui/Screens.hpp"

using namespace Roc;

static std::string sOut;
static int sBad = 0;

static void save(const char *name, const uint8_t *px)
{
    std::FILE *f = std::fopen((sOut + "/" + name + ".ppm").c_str(), "wb");
    if (!f) { ++sBad; return; }
    std::fprintf(f, "P6 240 240 255\n");
    for (int i = 0; i < kPixels; ++i) for (int s = 4; s >= 0; s -= 2) std::fputc((px[i] >> s & 3) * 85, f);
    std::fclose(f);
}

static Row row(int h, int m, int metres, Row::Kind k = Row::FOOT) { Row r; r.minute = uint16_t(h * 60 + m); r.dm = uint16_t(metres * 10); r.kind = k; return r; }

static Day day(int32_t d, std::vector<Row> rows)
{
    Day x;
    x.day = d;
    for (const Row &r : rows) { x.row[x.count++] = r; x.dm += r.counts() ? r.dm : 0; }
    return x;
}

int main(int, char **argv)
{
    sOut = argv[1];
    static uint8_t px[kPixels + 64], dial[kPixels];
    auto s = std::make_unique<Screens>(px, dial);
    const auto draw = [&](const char *name, const View &v) {
        s->paint(v);
        for (int i = 0; i < 64; ++i) sBad += px[kPixels + i] != 0;
        for (int i = 0; i < kPixels; ++i) sBad += px[i] > 63;
        save(name, px);
    };
    const auto simple = [](Scene x) { View v; v.scene = x; return v; };
    View v;
    v.today = 62;
    draw("a_home", v);
    v.rising = true; v.needle = 12; v.gain = 46; v.peak = 5; v.climbed = 2356;
    draw("a_climb", v);
    v.peak = 12; v.climbed = 12480;
    draw("a_mars", v);
    v.lift = true; v.needle = 18;
    draw("a_lift", v);
    draw("a_first", simple(Scene::FIRST));
    draw("a_find", simple(Scene::FINDING));
    draw("x_nosensor", simple(Scene::NO_SENSOR));
    draw("a_storm", simple(Scene::HOLD));
    draw("a_lap", simple(Scene::LAP));
    v = simple(Scene::PEAK);
    v.climbed = 2356;
    v.peak = 5; draw("a_peak", v);
    v.peak = 7; draw("a_next", v);
    v.peak = 4; draw("x_done", v);
    v.peak = 11; v.lap = 2; v.climbed = 10000; draw("x_venus", v);
    v = simple(Scene::REACHED);
    for (int i = 0; i < kPeaks; ++i) {
        v.peak = uint8_t(i);
        char n[8];
        std::snprintf(n, sizeof n, "p_%02d", i);
        draw(n, v);
        if (i == 5) draw("a_reached", v);
        if (i == 14) draw("a_olympus", v);
    }
    static Log log;
    const int32_t thu = 20446 - 20446 % 7 + 7 * 60;          // a Thursday
    const auto put = [&](const Day &d) { log.day[d.day % 7] = d; };
    put(day(thu, {row(9, 5, 38, Row::LIFT), row(12, 40, 62), row(18, 20, 46)}));
    put(day(thu - 1, {row(9, 0, 88)}));
    put(day(thu - 2, {row(9, 0, 41)}));
    put(day(thu - 3, {row(9, 0, 182)}));
    v = simple(Scene::DAYS);
    v.log = &log; v.now = v.day = thu;
    draw("a_days", v);
    v.scene = Scene::DAY; v.selected = 2;
    draw("a_day", v);
    log.day[thu % 7].row[0].kind = Row::ADDED;
    log.day[thu % 7].dm += 380;
    draw("a_day2", v);
    // Long lists, and the longest texts.
    put(day(thu - 6, {row(9, 0, 1234)}));
    v.scene = Scene::DAYS; v.selected = 6;
    draw("x_days_end", v);
    put(day(thu, {row(6, 0, 3), row(7, 0, 1204, Row::LIFT), row(8, 30, 9, Row::HELD), row(10, 0, 12, Row::OFF), row(22, 45, 1888)}));
    v.scene = Scene::DAY;
    for (int i = 0; i < 5; ++i) { v.selected = uint8_t(i); draw(("x_day_" + std::to_string(i)).c_str(), v); }
    v.day = thu - 5;
    v.selected = 0;
    draw("x_day_none", v);
    v = View(); v.today = 1888; v.needle = -9;
    draw("x_home_big", v);
    v.rising = true; v.gain = 1204; v.peak = 11; v.climbed = 8850; v.needle = 60;
    draw("x_climb_big", v);
    std::printf(sBad ? "screens: %d BAD\n" : "screens: ok\n", sBad);
    return sBad != 0;
}
