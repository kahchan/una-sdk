// Whole runs through Run.cpp, faster than real time. From this folder:
// c++ -std=c++17 -Wall -Wextra -I ../Software/Libs/Header run_test.cpp ../Software/Libs/Sources/R*.cpp -o /tmp/run_test && /tmp/run_test <folder with the mock GPX files>
#include "gpx.hpp"

using namespace Five;
static int sFailures = 0;
#define CHECK(x, ...) ((x) ? void() : (void)(++sFailures, std::printf("FAIL line %d: %s  ", __LINE__, #x), std::printf("" __VA_ARGS__), std::printf("\n")))

struct Opt { double stretch = 1, noise = 0; unsigned seed = 0; int lostFrom = 1 << 30, lostTo = 0; int end = 0; };

static Run sRun;
static Track sTrack[4];
static Splits sSplits[4];
constexpr uint32_t T0 = 4294000000u;   // the kernel's clock may wrap in a run

// Returns the elapsed time of the last step.
static uint32_t play(const Gpx &g, const Opt &o, const Track *course, Geo start)
{
    sRun.start(T0, course, start, 1800);
    const int end = o.end ? o.end : int(g.secs() * o.stretch);
    for (int s = 0; s <= end; ++s) {
        if (s < o.lostFrom || s >= o.lostTo) sRun.fix(T0 + s * 1000u, g.at(s, o.stretch, o.noise, o.seed));
        sRun.tick(T0 + s * 1000u);
    }
    return T0 + end * 1000u;
}

int main(int, char **argv)
{
    for (const char *name : {"porirua", "clapham"}) {
        const Gpx g((std::string(argv[1]) + "/" + name + "-mock.gpx").c_str());
        const double real = name[0] == 'p' ? 5010 : 5000;

        // First run: no course yet.
        sRun.mark(play(g, {}, nullptr, {}));
        sRun.finish(false, sTrack[0], sSplits[0]);
        const Geo home = sRun.origin();
        std::printf("%s: %u m measured of %.0f (%+.1f %%), %u s, %u points\n", name, sSplits[0].metres, real, (sSplits[0].metres - real) / real * 100, sSplits[0].secs, sTrack[0].n);
        CHECK(std::fabs(sSplits[0].metres - real) < .02 * real);
        CHECK(sSplits[0].secs == g.secs());

        // A week later, 4 % slower and with another GPS wander. The gap must be the real one all the way.
        const Opt slow{1.04, 3, 2};
        double worst = 0;
        sRun.start(T0, &sTrack[0], home, 1800);
        for (int s = 0; s <= g.secs() * slow.stretch; ++s) {
            sRun.fix(T0 + s * 1000u, g.at(s, slow.stretch, slow.noise, slow.seed));
            const double gap = sSplits[0].timeAt(sRun.metres()) - s, truth = s / slow.stretch - s;
            if (s > 60) worst = std::max(worst, std::fabs(gap - truth));
        }
        std::printf("  gap to last week: at worst %.1f s wrong, second run %.0f m\n", worst, sRun.metres());
        CHECK(worst < 10);

        // Tunnel of 90 s in the middle, on a known course and on a new one.
        for (const Track *course : {(const Track *)&sTrack[0], (const Track *)nullptr}) {
            const uint32_t end = play(g, {1, 2, 3, 600, 690}, course, home);
            CHECK(!sRun.lost());
            std::printf("  90 s without GPS, %s course: %.0f m\n", course ? "known" : "new", sRun.metres());
            CHECK(std::fabs(sRun.metres() - real) < (course ? .02 : .03) * real);
            sRun.mark(end);
            sRun.finish(false, sTrack[1], sSplits[1]);
            int est = 0;
            for (int i = 0; i < sTrack[1].n; ++i) est += sTrack[1].p[i].est();
            CHECK(est >= 1 && est < 45, "%d", est);
            for (int i = 1; i < 49; ++i) CHECK(sSplits[1].at[i] >= sSplits[1].at[i - 1]);
        }

        // Lost for good at 3 km; the runner says it was 5 km.
        uint32_t end = play(g, {1, 2, 4, 900, 1 << 30}, &sTrack[0], home);
        CHECK(sRun.lost());
        sRun.mark(end);
        CHECK(sRun.markedLost());
        sRun.finish(true, sTrack[1], sSplits[1]);
        const Pt a = sTrack[1].p[sTrack[1].n - 1].at(), b = sTrack[0].p[sTrack[0].n - 1].at();
        CHECK(distance(a, b) < 2);
        CHECK(std::abs(sSplits[1].metres - sSplits[0].metres) < 5);
        CHECK(sSplits[1].secs == int(g.secs()));
        // ... or was not 5 km.
        sRun.finish(false, sTrack[1], sSplits[1]);
        CHECK(sSplits[1].metres > 2800 && sSplits[1].metres < 3200, "%u", sSplits[1].metres);

        // Open is pressed early by mistake, then "Go on": the mark must not cut the run, and the walk after the line must not count.
        end = play(g, {1, 0, 0, 1 << 30, 0, 1300}, nullptr, {});
        sRun.mark(end);
        for (int s = 1301; s <= g.secs(); ++s) sRun.fix(T0 + s * 1000u, g.at(s));
        sRun.mark(T0 + uint32_t(g.secs()) * 1000u);
        for (int s = 1; s < 300; ++s) sRun.fix(T0 + uint32_t(g.secs() + s) * 1000u, g.at(g.secs() - s));
        sRun.finish(false, sTrack[1], sSplits[1]);
        CHECK(sSplits[1].secs == sSplits[0].secs && std::abs(sSplits[1].metres - sSplits[0].metres) <= 1, "%u %u", sSplits[1].metres, sSplits[0].metres);

        // One wild fix 400 m away changes nothing; standing still does not add distance.
        play(g, {1, 0, 0, 1 << 30, 0, 600}, nullptr, {});
        const float before = sRun.metres();
        Geo off = g.at(601);
        off.lat += .0036f;
        sRun.fix(T0 + 601000, off);
        CHECK(sRun.metres() == before);
        for (int s = 602; s < 900; ++s) sRun.fix(T0 + s * 1000u, g.at(600 + (s & 1)));
        CHECK(sRun.metres() - before < 12, "%.1f", sRun.metres() - before);

        // The clock alone: no fix at all.
        sRun.start(T0, &sTrack[0], home, 1800);
        CHECK(!sRun.tick(T0 + 9000) && sRun.tick(T0 + 10000) && !sRun.tick(T0 + 11000));
        sRun.mark(T0 + 1500000);
        sRun.finish(true, sTrack[1], sSplits[1]);
        CHECK(sTrack[1].n > 300 && sTrack[1].p[5].est() && sSplits[1].secs == 1500 && std::abs(sSplits[1].metres - sSplits[0].metres) < 5);
        // GPS comes only after 5 minutes, on a course the watch knows.
        sRun.start(T0, &sTrack[0], home, 1500);
        for (int s = 0; s <= g.secs(); ++s) { if (s > 300) sRun.fix(T0 + s * 1000u, g.at(s)); sRun.tick(T0 + s * 1000u); }
        CHECK(std::fabs(sRun.metres() - real) < .02 * real, "%.0f", sRun.metres());

        // Twice the distance still fits the memory.
        sRun.start(T0, nullptr, {}, 1800);
        for (int s = 0; s <= g.secs() * 2; ++s) sRun.fix(T0 + s * 1000u, g.at(s <= g.secs() ? s : 2 * g.secs() - s));
        CHECK(std::fabs(sRun.metres() - 2 * real) < .03 * 2 * real, "%.0f", sRun.metres());
    }
    const Splits even = Splits::even(1500);
    CHECK(std::fabs(even.timeAt(2500) - 750) < 1 && std::fabs(even.metresAt(750) - 2500) < 5 && even.timeAt(5000) == 1500);
    std::printf(sFailures ? "%d FAILED\n" : "run_test: all passed\n", sFailures);
    return sFailures != 0;
}
