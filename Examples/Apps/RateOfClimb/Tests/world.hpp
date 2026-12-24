#pragma once
// A made-up body on a made-up planet: what a wrist barometer and a pedometer would report. All sizes of the noise are
// assumptions, except the 3 Pa of the sensor (the SDK's simulator) and its 1.6 Pa steps (MS5837-02BA datasheet).
#include <cmath>
#include <functional>
#include <random>
#include <vector>

struct Leg { double secs, rate, cadence; bool foot = true; };   // rate: m/s upward; cadence: steps/s

struct Air {
    double drift = 0;        // hPa an hour; below 0 it falls and looks like a climb
    double gust = 0;         // Pa, 1 sigma, 6 s long: walking outside in wind
    double doors = 0;        // Pa, a step up or down each few minutes: ventilation, doors
    double missed = 0;       // share of the steps the wrist does not feel
    int    late = 10;        // steps before a pedometer believes a walk
};

struct World {
    std::mt19937 rng;
    Air air;
    double t = 0, height = 50, truth = 0, p0 = 101325, gust = 0, room = 0, step = 0, idle = 99;
    int bout = 0;
    uint32_t count = 1000;
    double period = 2;
    std::function<void(uint32_t, float)> onPressure;
    std::function<void(uint32_t, uint32_t)> onSteps;
    std::function<void(uint32_t)> onSecond;
    uint32_t t0 = 4294900000u;                                 // the clock wraps

    explicit World(unsigned seed, Air a = {}) : rng(seed), air(a) {}
    double normal() { return std::normal_distribution<double>()(rng); }
    double unit() { return std::uniform_real_distribution<double>()(rng); }
    uint32_t ms() const { return t0 + uint32_t(std::llround(t * 1000)); }

    void go(const Leg &l)
    {
        const long n = std::lround(l.secs * 2);
        for (long i = 0; i < n; ++i) {
            t += .5;
            height += l.rate * .5;
            if (l.foot && l.rate > 0) truth += l.rate * .5;
            p0 += air.drift * 100 / 7200;
            gust += -gust / 12 + air.gust * std::sqrt(1 / 6.) * normal();
            if (air.doors && unit() < 1 / 360.) room = air.doors * normal();
            step += l.cadence * .5;
            idle = l.cadence > 0 ? 0 : idle + .5;
            if (idle > 3) bout = 0;
            for (; step >= 1; step -= 1) {
                if (unit() < air.missed) continue;
                if (++bout == air.late) count += air.late;
                else if (bout > air.late) ++count;
                else continue;
                onSteps(ms(), count);
            }
            if (std::fmod(t, period) == 0) {
                const double arm = l.cadence > 0 ? .15 * normal() : .05 * normal();
                const double p = p0 * std::pow(1 - (height + arm) / 44330, 5.255877) + 3 * normal() + gust + room;
                onPressure(ms(), float(std::round(p / 1.6) * 1.6));
            }
            if (std::fmod(t, 1) == 0 && onSecond) onSecond(ms());
        }
    }
    void go(const std::vector<Leg> &legs) { for (const Leg &l : legs) go(l); }
};

// Everyday legs.
inline Leg sit(double min) { return {min * 60, 0, 0}; }
inline Leg stand(double s) { return {s, 0, 0}; }
inline Leg walk(double min, double grade = 0) { return {min * 60, 1.35 * grade, 1.8}; }
inline Leg stairs(double metres, double perStep = .175, double cadence = 1.6) { return {std::fabs(metres) / perStep / cadence, metres > 0 ? perStep * cadence : -perStep * cadence, cadence}; }
inline Leg lift(double metres, double speed = 1) { return {std::fabs(metres) / speed, metres > 0 ? speed : -speed, 0, false}; }
inline Leg car(double min, double rate) { return {min * 60, rate, 0, false}; }
