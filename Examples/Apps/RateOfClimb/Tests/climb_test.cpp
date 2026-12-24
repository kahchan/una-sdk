// The counting on made-up days: many random versions of each case. Prints a table; the limits below are what the app promises.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "Climb.hpp"
#include "world.hpp"

using namespace Roc;

struct Got { double truth = 0, foot = 0, lift = 0, held = 0; bool hold = false; };

static Got run(const std::vector<Leg> &legs, Air air, unsigned seed, uint32_t lag = 0)
{
    World w(seed, air);
    if (const char *p = std::getenv("PERIOD")) w.period = std::atof(p);
    Climb c;
    Got g;
    w.onPressure = [&](uint32_t ms, float pa) { c.pressure(ms, pa); };
    w.onSteps = [&](uint32_t ms, uint32_t n) { c.steps(ms, n); };
    w.onSecond = [&](uint32_t ms) {
        Gain x;
        while (c.next(ms - lag, x)) (x.kind == Gain::LIFT ? g.lift : x.held ? g.held : g.foot) += x.metres;
        g.hold = g.hold || c.hold();
    };
    c.steps(w.ms(), w.count);
    w.go(sit(2));
    w.go(legs);
    w.go(sit(3));
    g.truth = w.truth;
    return g;
}

static std::vector<Leg> times(int n, std::vector<Leg> a) { std::vector<Leg> r; while (n--) r.insert(r.end(), a.begin(), a.end()); return r; }

int main()
{
    int bad = 0;
    std::printf("%-44s %7s %7s %6s %6s %6s %6s %5s\n", "", "true m", "counted", "low", "high", "lift", "held", "hold%");
    // Limits: the mean counted must be from lo to hi, in metres.
    const auto test = [&](const char *name, std::vector<Leg> legs, Air air, double lo, double hi) {
        constexpr int kN = 200;
        Got s;
        std::vector<double> foot;
        int holds = 0;
        for (int i = 0; i < kN; ++i) {
            const Got g = run(legs, air, 1000 + i);
            s.truth += g.truth / kN; s.foot += g.foot / kN; s.lift += g.lift / kN; s.held += g.held / kN;
            holds += g.hold;
            foot.push_back(g.foot);
        }
        std::sort(foot.begin(), foot.end());
        const bool ok = s.foot >= lo && s.foot <= hi;
        bad += !ok;
        std::printf("%-44s %7.1f %7.1f %6.1f %6.1f %6.1f %6.1f %5d %s\n", name, s.truth, s.foot, foot[kN / 20], foot[kN * 19 / 20], s.lift, s.held, holds * 100 / kN, ok ? "" : "BAD");
    };
    const auto flight = [](double m) { return std::vector<Leg>{walk(.5), stairs(m), walk(1)}; };
    test("one storey, 2.6 m", flight(2.6), {}, 2.0, 3.0);
    test("one storey, 3 m", flight(3), {}, 2.6, 3.4);
    test("one storey from a chair", {stairs(3), sit(1)}, {}, 2.4, 3.4);
    test("up, 20 s at the top, down", {stairs(3), stand(20), stairs(-3), sit(1)}, {}, 2.0, 3.4);
    test("up and at once down", {stairs(3), stairs(-3), sit(1)}, {}, 0, 3.4);
    test("5 x up and down 4 storeys", times(5, {stairs(12), stairs(-12)}), {}, 54, 62);
    test("5 x up and down 1 storey", times(5, {stairs(3), stairs(-3)}), {}, 0, 17);
    test("4 storeys, 12 m", flight(12), {}, 11, 13);
    test("4 storeys, two stairs at a time", {walk(.5), stairs(12, .34, 1.5), walk(1)}, {}, 11, 13);
    test("10 storeys with a rest, 30 m", {stairs(15), stand(40), stairs(15), walk(1)}, {}, 28, 32);
    test("4 storeys, hand on the rail (40% steps)", flight(12), {0, 0, 0, .6}, 0, 13);
    test("hill 8 %, 30 min", {walk(30, .08), walk(3)}, {}, 185, 200);
    test("hill 3 %, 30 min", {walk(30, .03), walk(3)}, {}, 66, 76);
    test("hill 1.5 %, 30 min", {walk(30, .015), walk(3)}, {}, 0, 38);
    test("lift, 2 storeys", {walk(1), stand(25), lift(6), walk(1)}, {}, 0, 3);
    test("lift, 1 storey", {walk(1), stand(25), lift(3, .6), walk(1)}, {}, 0, 3.4);
    test("lift, 8 storeys", {walk(1), stand(25), lift(24, 1.5), walk(1)}, {}, 0, 1);
    test("lift, nobody waits", {walk(1), stand(5), lift(24, 1.5), stand(2), walk(1)}, {}, 0, 1);
    test("house lift, 0.4 m/s, 1 storey", {walk(1), stand(10), lift(3, .4), walk(1)}, {}, 0, 3.4);
    test("fast stairs, runner, 12 m", {walk(.5), stairs(12, .2, 2.8), walk(1)}, {}, 11, 13);
    test("stairs, then the lift", {stairs(9), stand(15), lift(24, 1.5), walk(1)}, {}, 7, 10);
    test("car up a hill, 100 m", {sit(5), car(4, .42), sit(5)}, {}, 0, .5);
    test("desk, 8 h, 1 hPa/h", {sit(480)}, {-1, 0, 0}, 0, .5);
    test("desk, 8 h, 6 hPa/h", {sit(480)}, {-6, 0, 0}, 0, .5);
    test("walk on the flat, 1 h", {walk(60)}, {}, 0, .5);
    test("walk on the flat, 1 h, 3 hPa/h", {walk(60)}, {-3, 0, 0}, 0, 1);
    test("walk on the flat, 1 h, 9 hPa/h", {walk(60)}, {-9, 0, 0}, 0, 80);
    test("sit 20 min, stairs, 9 hPa/h", {sit(20), stairs(6), sit(20)}, {-9, 0, 0}, 0, 1);
    test("office day, doors 6 Pa", times(40, {sit(10), walk(1.5)}), {0, 0, 6}, 0, 4);
    test("office day, doors 15 Pa", times(40, {sit(10), walk(1.5)}), {0, 0, 15}, 0, 60);
    test("flat walk 1 h, breeze 5 Pa", {walk(60)}, {0, 5, 0}, 0, 3);
    test("flat walk 1 h, wind 12 Pa", {walk(60)}, {0, 12, 0}, 0, 10);
    test("flat walk 1 h, gale 30 Pa", {walk(60)}, {0, 30, 0}, 0, 30);
    test("hill 8 %, 30 min, wind 12 Pa", {walk(30, .08), walk(3)}, {0, 12, 0}, 180, 205);
    test("a day: 6 x 1 storey, 2 x 4, 1 h walk", {sit(30), stairs(3), sit(60), stairs(3), walk(5), stairs(12), sit(60), stairs(3), walk(60), stairs(3), sit(60), stairs(12), sit(60), stairs(3), sit(30), stairs(3)}, {-1, 3, 3}, 38, 46);
    std::printf(bad ? "climb: %d BAD\n" : "climb: ok\n", bad);
    return bad != 0;
}
