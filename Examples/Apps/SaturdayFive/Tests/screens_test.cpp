// Draws every screen to PPM files and counts the work of the heavy ones. From this folder:
// c++ -std=c++17 -O2 -Wall -Wextra -I ../Software/Libs/Header -I ../Software/Apps/LVGL-GUI/gui/include screens_test.cpp ../Software/Libs/Sources/{Route,Run,Qr}.cpp ../Software/Apps/LVGL-GUI/gui/src/{Canvas,Rosette,Screens}.cpp ../Software/Apps/LVGL-GUI/assets/images/glyphs.cpp -o /tmp/screens_test && /tmp/screens_test <GPX folder> <output folder>
#include "gpx.hpp"

#ifdef __APPLE__
#include <libproc.h>
#include <unistd.h>
#endif

#include "Qr.hpp"
#include "gui/Screens.hpp"

using namespace Five;
static int sFailures = 0;
#define CHECK(x) ((x) ? void() : (void)(++sFailures, std::printf("FAIL line %d: %s\n", __LINE__, #x)))

// Instructions of this process so far, where the system can say. The watch's core is another one (Cortex-M33), but the
// count of simple instructions is a fair first estimate of its work.
static double instructions()
{
#ifdef __APPLE__
    rusage_info_v4 r{};
    proc_pid_rusage(getpid(), RUSAGE_INFO_V4, reinterpret_cast<rusage_info_t *>(&r));
    return double(r.ri_instructions);
#else
    return 0;
#endif
}
template <typename F> static double cost(const char *name, int times, F f)
{
    const double a = instructions();
    for (int i = 0; i < times; ++i) f(i);
    const double m = (instructions() - a) / times / 1e6;
    std::printf("  %-34s %6.2f M instructions\n", name, m);
    return m;
}

static uint8_t sPixels[kPixels];
static Screens sScreens(sPixels);
static std::string sOut;
static void save(const char *name)
{
    FILE *f = std::fopen((sOut + "/" + name + ".ppm").c_str(), "wb");
    std::fprintf(f, "P6\n240 240\n255\n");
    for (uint8_t p : sPixels) for (int s : {4, 2, 0}) std::fputc((p >> s & 3) * 85, f);
    std::fclose(f);
}
static void shot(const char *name, const View &v) { sScreens.paint(v); save(name); }

static Track sTrack, sGapTrack;
static Line sWeek[53], sOther;
static Fit sFit;
static Geo sHome;

static void weekLine(const Gpx &g, unsigned seed, const Track *course, Track &track, Line &line, int lostFrom = 1 << 30, int lostTo = 0)
{
    static Run run;
    static Calm calm;
    Splits s;
    run.start(0, course, sHome, 1500);
    for (int t = 0; t <= g.secs(); ++t) {
        if (t < lostFrom || t > lostTo) run.fix(t * 1000u, g.at(t, 1, 4, seed));
        run.tick(t * 1000u);
    }
    run.mark(uint32_t(g.secs()) * 1000u);
    run.finish(true, track, s);
    if (!course) sHome = run.origin();
    calm.set(track);
    if (!course) sFit = fitCourse(calm);
    lineFor(calm, sFit, line);
}

int main(int, char **argv)
{
    const std::string gpx = argv[1];
    sOut = argv[2];
    static Track first;
    {
        const Gpx clapham((gpx + "/clapham-mock.gpx").c_str());
        Track t;
        weekLine(clapham, 1, nullptr, t, sOther);
    }
    const Gpx g((gpx + "/porirua-mock.gpx").c_str());
    weekLine(g, 0, nullptr, first, sWeek[0]);
    std::printf("fit: %.4f px a metre, %d points\n", sFit.scale, sWeek[0].n);
    for (int i = 1; i < 52; ++i) weekLine(g, i, &first, sTrack, sWeek[i]);
    static Line gapLine;
    weekLine(g, 50, &first, sGapTrack, gapLine, 930, 2000);

    // Every line must stay off the numbers in the middle.
    for (const Line &l : sWeek) for (int i = 0; i < l.n; ++i) { const float r = std::hypot(l.at(i).x, l.at(i).y); CHECK(r > 55 && r < 104); }

    Album album;
    const auto missed = [](int i) { return i == 6 || i == 17 || i == 18 || (i > 27 && i < 31) || i == 41; };
    const auto upTo = [&](int n) { for (int i = 0; i < 53; ++i) album.week[i] = i < n && !missed(i) ? &sWeek[i] : nullptr; album.pencil = n ? &sWeek[n - 1] : nullptr; sScreens.setAlbum(album); };
    sScreens.setCourse(&sWeek[0]);

    View v;
    for (int i = 0; i < 4; ++i) { v.scene = Scene::INTRO; v.play = (float[]){.12f, .35f, .55f, .95f}[i]; char n[] = "intro0"; n[5] += i; shot(n, v); }
    upTo(0);
    v.scene = Scene::EMPTY; shot("home0", v);
    v.hasKept = true; shot("home0kept", v);
    upTo(50);
    v = View(); v.scene = Scene::HOME; v.week = 49; v.secs = 24 * 60 + 37; v.date = {2026, 12, 12}; v.act = "Start"; v.canStep = true; shot("home", v);
    v.scene = Scene::FINDING; v.play = 160 / 360.f; shot("gps", v);
    v.scene = Scene::NO_FIX; shot("nofix", v);
    v = View(); v.scene = Scene::READY; v.title = "Porirua"; v.rows[0] = {"Last week", 1477}; v.rows[1] = {"Best here", 1438}; v.rows[2] = {"Target", 1500}; v.rowCount = 3; shot("ready", v);
    v.row = 2; shot("target", v);
    v.rows[0] = {"No rival", 0}; v.rows[1] = v.rows[2]; v.rowCount = 2; v.row = 0; v.title = "New course"; shot("ready2", v);
    v = View(); v.scene = Scene::RUN; v.km = 2.4f; v.rivalKm = 2.31f; v.gap = 26; v.secs = 11 * 60 + 18; shot("run", v);
    v.km = 3.6f; v.rivalKm = 3.65f; v.gap = -14; v.secs = 17 * 60 + 2; shot("behind", v);
    v.rivalKm = -1; v.km = 2.4f; v.secs = 12 * 60 + 19; shot("runfirst", v);
    v.lost = true; v.km = 3.1f; v.secs = 16 * 60 + 58; shot("lost", v);
    v = View(); v.scene = Scene::SPLIT; v.split = 3; v.secs = 281; v.note = "0:14 quicker"; shot("split", v);
    v.secs = 23 * 60 + 42;
    v.scene = Scene::ASK; shot("ask", v);
    v.scene = Scene::STOP; v.secs = 14 * 60 + 31; shot("stop", v);
    v.scene = Scene::SHORT; v.km = 3.19f; shot("short", v);
    v = View(); v.scene = Scene::DONE; v.act = "Ink"; v.secs = 23 * 60 + 42; v.note = "0:55 quicker"; v.note2 = "than last week"; shot("done", v);
    upTo(51);
    v = View(); v.scene = Scene::INK; v.week = 50; v.secs = 23 * 60 + 42; v.date = {2026, 12, 19};
    int n = 0;
    for (float p : {.02f, .25f, .5f, .75f, .95f}) { v.play = p * 5 / 7.5f; char s[] = "ink0"; s[3] += n++; shot(s, v); }
    v.play = 5.75f / 7.5f; shot("wave0", v);
    v.play = 6.6f / 7.5f; shot("wave1", v);
    v.scene = Scene::HOME; v.act = "Code"; v.canStep = true; shot("inked", v);
    v.week = 33; v.secs = 25 * 60 + 20; v.date = {2026, 8, 22}; v.act = "View"; shot("scroll", v);
    v.scene = Scene::WEEK; v.track = &first; v.title = "Porirua"; shot("week", v);
    v.track = &sGapTrack; shot("gapweek", v);
    v.scene = Scene::KEPT; v.track = &first; v.title = "2.8 km"; v.secs = 926; shot("kept", v);
    v.track = nullptr; shot("kept0", v);
    album.week[50] = &gapLine; sScreens.setAlbum(album);
    v.scene = Scene::HOME; v.week = 50; shot("gapink", v);
    v = View(); v.scene = Scene::CODE; v.id = "A0000000"; shot("code", v);
    v.scene = Scene::NO_ID; shot("noid", v);
    v.scene = Scene::ENTER_ID; v.id = "A0000000-"; v.digit = 3; shot("enter", v);
    upTo(1);
    v = View(); v.scene = Scene::HOME; v.act = "Code"; v.secs = 1422; v.date = {2026, 1, 3}; shot("inked1", v);
    // A trip away: the inked weeks stay, the pencil follows the last run.
    upTo(23);
    album.week[22] = &sOther; album.pencil = &sOther; sScreens.setAlbum(album);
    v.week = 22; v.canStep = true; shot("newinked", v);

    std::printf("cost of drawing\n");
    upTo(51);
    v = View(); v.scene = Scene::INK; v.week = 50; v.secs = 1422; v.date = {2026, 12, 19};
    cost("rosette from nothing (once)", 3, [&](int i) { sScreens.setAlbum(album); v.play = i * .001f; sScreens.paint(v); });
    cost("inking, a frame", 50, [&](int i) { v.play = i / 75.f; sScreens.paint(v); });
    cost("the wave, a frame", 24, [&](int i) { v.play = (51 + i) / 75.f; sScreens.paint(v); });
    cost("first open, a frame", 60, [&](int i) { View w; w.scene = Scene::INTRO; w.play = i / 60.f; sScreens.paint(w); });
    v.scene = Scene::HOME; sScreens.paint(v);
    cost("home, step to another week", 50, [&](int i) { v.week = i % 17; sScreens.paint(v); });
    View r; r.scene = Scene::RUN; r.rivalKm = 2; r.km = 2.1f;
    sScreens.setCourse(&sWeek[0]);
    cost("run, the first time", 1, [&](int) { sScreens.paint(r); });
    cost("run, each second", 50, [&](int i) { r.secs = i; sScreens.paint(r); });
    static Calm calm;
    calm.set(first);
    cost("place a new course (once)", 3, [&](int) { sFit = fitCourse(calm); });

    std::printf(sFailures ? "%d FAILED\n" : "screens_test: all passed\n", sFailures);
    return sFailures != 0;
}
