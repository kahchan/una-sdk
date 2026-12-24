#undef NDEBUG  // asserts wrap calls that tick the engine
#include <cassert>
#include <cstdio>
#include "Day.hpp"

using namespace intermezzo;
constexpr Activity S = Activity::Still, W = Activity::Walking, N = Activity::NoData;

// The engine with a clock that keeps time: elapsed time is the step in seconds of day, and going back is a new day.
struct Clock : Engine {
    uint32_t at = 0, date = 1;
    uint8_t tick(uint32_t t, uint8_t wd, Activity a, uint32_t steps = 0, uint32_t shake = 0) {
        const uint32_t dt = t < at ? 0 : t - at;
        date += t < at;
        at = t;
        return Engine::tick({t, wd, date, dt, a, steps, shake});
    }
    uint8_t go(uint32_t t) { return Engine::go(at ? t - at : 0); }
    uint8_t later(uint32_t t) { return Engine::later(t - at); }
};

static uint8_t run(Clock& e, uint32_t& t, int n, Activity a, uint8_t wd = 0) {
    uint8_t ev = 0;
    for (int i = 0; i < n; i++, t += 10) ev |= e.tick(t, wd, a);
    return ev;
}
static uint8_t one(Clock& e, uint32_t& t, Activity a = S) { return run(e, t, 1, a); }

// Time of the first tick that raises ev; t is left one tick after it.
static uint32_t until(Clock& e, uint32_t& t, uint8_t ev, Activity a = S) {
    for (;;) {
        const uint32_t at = t;
        t += 10;
        if (e.tick(at, 0, a) & ev) return at;
        assert(at < 86400);
    }
}

static int raw(const Engine& e, int i) { return (e.log[i / 4] >> (2 * (i % 4))) & 3; }

static void parity(uint32_t step, int tol) {
    // Tick-quantisation lag: elapsed time is charged to the previous activity, so sit starts
    // one sample after a walk ends. That is +10 s at 10 s ticks and up to +2 min at 60 s ticks.
    // replay.py day(): walks as minute ranges
    static const int walks[][2] = {{540, 548}, {602, 605}, {691, 693}, {750, 790}, {898, 901}, {980, 982}};
    static const int want[] = {9 * 60 + 47, 10 * 60 + 44, 11 * 60 + 20, 12 * 60 + 12, 13 * 60 + 49, 14 * 60 + 31, 15 * 60 + 40, 17 * 60 + 1};
    Clock e;
    e.rules.lunchCredit = false;
    int n = 0, falsePrompts = 0;
    uint32_t lastWalk = 0, walkUntil = 0;
    for (uint32_t t = 9 * 3600; t < 17 * 3600 + 1800; t += step) {
        bool w = t < walkUntil;
        for (auto& x : walks) w |= t / 60 >= (uint32_t)x[0] && t / 60 < (uint32_t)x[1];
        if (w) lastWalk = t;
        if (e.tick(t, 0, w ? W : S) & Due) {
            assert(n < 8);
            const int m = t / 60;
            printf("step %us prompt %d  engine %02d:%02d:%02d  replay %02d:%02d\n", (unsigned)step, n, m / 60, m % 60, (int)(t % 60), want[n] / 60, want[n] % 60);
            assert(m >= want[n] - tol && m <= want[n] + tol);
            falsePrompts += t - lastWalk <= 900;
            walkUntil = t + 130;
            n++;
        }
    }
    printf("prompts=%d false=%d longest=%u min taken=%d\n", n, falsePrompts, (unsigned)e.longestMin(), e.taken);
    assert(n == 8 && e.prompts == 8 && e.taken == 8);
    assert(falsePrompts == 0 && e.longestMin() <= 41);
}

static void window() {
    Clock e;
    uint32_t t = 6 * 3600;
    assert(run(e, t, (9 * 3600 - t) / 10, S) == 0);
    assert(until(e, t, Due) == 9 * 3600 + 40 * 60);  // sit counts only inside the window: 40 min cap after 09:00

    Clock sat;
    t = 9 * 3600;
    assert(run(sat, t, 51 * 90, S, 5) == 0);
    t = 9 * 3600;
    assert(run(sat, t, 51 * 90, S, 6) == 0);

    Clock eve;
    t = 17 * 3600 + 1800;
    assert(run(eve, t, 360, S) == 0);
}

static void customWindow() {
    Clock e;
    e.window = {28, 60, false};  // 07:00-15:00
    uint32_t t = 6 * 3600;
    assert(run(e, t, 360, S) == 0);
    const uint32_t due = until(e, t, Due);
    assert(due >= 7 * 3600 + 1800 && due < 8 * 3600);
    Clock late;
    late.window = e.window;
    t = 15 * 3600;
    assert(run(late, t, 360 * 4, S) == 0);

    Clock sat;
    sat.window.everyDay = true;
    t = 9 * 3600;
    assert(run(sat, t, 360, S, 5) & Due);
    Clock mon;
    t = 9 * 3600;
    assert(run(mon, t, 360 * 8, S, 5) == 0);

    Clock closed;  // the window moves under an open prompt
    t = 9 * 3600;
    until(closed, t, Due);
    assert(closed.prompt);
    closed.window = {20, 38, false};
    assert(one(closed, t) == Closed && !closed.prompt && closed.taken == 0 && closed.cell((t - 10) / 600) != 2);
}

static void reminderAndMissed() {
    Clock e;
    uint32_t t = 9 * 3600;
    const uint32_t due = until(e, t, Due);
    assert(run(e, t, 29, S) == 0);
    assert(one(e, t) == Reminder);
    assert(run(e, t, 59, S) == 0);  // once only
    assert(t == due + 900);
    assert(one(e, t) == Missed);
    assert(e.cell(due / 600) == 2 && raw(e, due / 600) == 2);
    assert(!e.prompt && e.sit == 0 && e.taken == 0 && e.sitMin() > 30);
    assert(until(e, t, Due) == due + 900 + 2400);  // fresh 30 + 10 cycle
    assert(e.prompts == 2);
}

static void snooze() {
    Clock e;
    uint32_t t = 9 * 3600;
    const uint32_t due = until(e, t, Due);
    for (int k = 0; k < 2; k++) {
        const uint32_t s = t;
        assert(e.later(s) == 0);
        assert(run(e, t, 90, S) == 0);  // quiet: no reminder, no missed
        assert(one(e, t) == Due && t == s + 910);
    }
    assert(e.prompts == 1);
    assert(e.later(t) == Missed);
    assert(e.cell(due / 600) == 2 && !e.prompt);

    Clock f;
    t = 9 * 3600;
    until(f, t, Due);
    f.later(t);
    until(f, t, Due);
    assert(run(f, t, 89, S) == 0);  // no Reminder after a snoozed Due: 2 unasked taps at most
}

static void burstTimeout() {
    Clock e;
    uint32_t t = 9 * 3600;
    until(e, t, Due);
    assert(e.go(t) == BurstStart);
    run(e, t, 5, W);  // 5 pins, then stops
    assert(run(e, t, 13, S) == Closed && e.prompt && !e.burstOn);  // stalled for 2 min: the break ends, the prompt stays
    const uint8_t ev = run(e, t, 75, S);
    assert(ev == Missed && !e.prompt);  // no Reminder: the wearer pressed GO
}

static void walkInSnooze() {
    Clock e;
    uint32_t t = 9 * 3600;
    until(e, t, Due);
    e.later(t);
    assert(run(e, t, 85, S) == 0);
    assert(!(run(e, t, 8, W) & Due));  // the snooze ends mid-burst: no second Due
}

static void lunchCredit() {
    uint32_t got[2];
    for (int credit = 0; credit < 2; credit++) {
        Clock e;
        e.rules.lunchCredit = credit;
        uint32_t t = 9 * 3600;
        run(e, t, 60, W);
        got[credit] = until(e, t, Due);
    }
    assert(got[0] == 9 * 3600 + 50 * 60);
    assert(got[1] == 10 * 3600 + 5 * 60);
}

static void burst() {
    Clock e;
    uint32_t t = 9 * 3600;
    assert(e.go(t) == BurstStart && e.go(t) == 0);
    assert(run(e, t, 9, W) == 0);
    assert(e.slot(7) && !e.slot(8));
    assert(one(e, t, W) == BurstDone && !e.burstOn);

    Clock g;
    t = 9 * 3600;
    g.go(t);
    assert(run(g, t, 4, W) == 0 && run(g, t, 5, S) == 0 && run(g, t, 5, W) == 0);
    assert(one(g, t, W) == BurstDone);

    Clock d;
    t = 9 * 3600;
    d.go(t);
    assert(run(d, t, 12, S) == 0 && d.burstOn);
    assert(one(d, t) == Closed && !d.burstOn);

    Clock slow;  // a pin a minute never stalls, so the 10 min limit ends it
    t = 9 * 3600;
    slow.go(t);
    uint8_t ev = 0;
    for (int i = 0; i < 30 && slow.burstOn; i++) ev |= run(slow, t, 1, W) | run(slow, t, 5, S);
    assert(ev & (Closed | BurstDone));
}

static void breakThreshold() {
    Clock e;
    uint32_t t = 9 * 3600;
    run(e, t, 20, S);
    run(e, t, 5, W);  // 40 s of walking charged
    assert(e.sit == 200 && e.breaks == 0);
    one(e, t, S);
    run(e, t, 5, W);  // not continuous
    assert(e.sit == 210 && e.breaks == 0);
    run(e, t, 5, W);
    assert(e.sit == 0 && e.breaks == 1);
    one(e, t);
    run(e, t, 8, W);  // flicker: second walk is not a new break
    assert(e.breaks == 1);
}

static void longestSit() {
    Clock e;
    uint32_t t = 9 * 3600;
    run(e, t, 510 * 6 + 1, S);  // ticks 09:00:00 .. 17:30:00; every prompt ignored
    assert(e.longestMin() == 510 && e.prompts > 1);
}

static void cells() {
    Clock e;
    uint32_t t = 9 * 3600;
    run(e, t, 3, W);
    run(e, t, 57, S);
    run(e, t, 2, W);
    assert(e.cell(54) == 1 && raw(e, 54) == 1);
    assert(e.cell(53) == 0 && e.cell(55) == 0);  // 20 s is not enough
    for (int i = 0; i < Engine::Cells; i++) assert(e.cell(i) == raw(e, i));
}

static void midnight() {
    Clock e;
    e.rules.lunchCredit = false;
    uint32_t t = 9 * 3600;
    run(e, t, 3, W);
    until(e, t, Due);
    assert(e.cell(54) == 1 && e.prompts == 1);
    e.tick(100, 0, S);
    for (int i = 0; i < Engine::Cells; i++) assert(e.cell(i) == 0);
    assert(e.prompts == 0 && e.breaks == 0 && e.longestMin() == 0 && !e.prompt && !e.rules.lunchCredit);
}

static void movedBeatsMissed() {
    Clock e;
    uint32_t t = 9 * 3600;
    const uint32_t due = until(e, t, Due);
    run(e, t, 5, W);  // 40 s of walking in the prompt's cell, short of a break
    assert(e.cell(due / 600) == 1);
    until(e, t, Missed);
    assert(e.cell(due / 600) == 1);
}

static void resume() {
    Clock e;
    uint32_t t = 9 * 3600;
    run(e, t, 30, S);
    const uint32_t sit = e.sitMin();
    e.resume();
    t += 3600;
    assert(run(e, t, 1, S) == 0 && e.sitMin() == sit);
}

// The field failures of 0.1.0. Each of these failed before 0.2.0.
static void noData() {
    Clock e;
    uint32_t t = 9 * 3600;
    assert(run(e, t, 6 * 240, N) == 0 && e.prompts == 0 && e.sitMin() == 0);  // a dead sensor is not a long sit
    until(e, t, Due);  // it works as soon as data comes
    assert(run(e, t, 7, N) == Closed && !e.prompt && e.cell((t - 70) / 600) != 2);  // the watch came off: not a miss
    const uint32_t sit = e.sitMin();
    run(e, t, 20, N);
    assert(e.sitMin() == sit && sit >= 40);  // washing your hands does not end a sit
    run(e, t, 40, N);
    assert(e.sitMin() == 0);
}

static void clockChanges() {
    Engine e;
    Tick k{9 * 3600, 0, 1, 10, S};
    for (; k.sec < 10 * 3600 + 1200; k.sec += 10) k.activity = k.sec % 3600 < 300 ? W : S, e.tick(k);
    const uint32_t sit = e.sit, breaks = e.breaks;
    assert(e.cell(54) == 1 && breaks);
    k.sec -= 11;  // the phone corrects the clock by a second
    e.tick(k);
    assert(e.cell(54) == 1 && e.breaks == breaks && e.sit == sit + 10);
    k.sec += 3 * 3600;  // a time zone: only real time counts
    e.tick(k);
    assert(e.sit == sit + 20);

    Engine b;  // the clock moves in a break
    k = {9 * 3600, 0, 1, 10, S};
    while (!(b.tick(k) & Due)) k.sec += 10;
    b.go(0);
    k.activity = W;
    for (int i = 0; i < 5; i++) b.tick(k);
    k.sec += 3600;
    assert(b.tick(k) == 0 && b.burstOn && b.filled == 5);
    k.day++;
    assert(b.tick(k) == Closed && !b.burstOn && !b.prompt);
}

static void otherMovement() {
    for (int how = 0; how < 3; how++) {  // steps only, steps in late batches, star jumps
        Clock e;
        uint32_t t = 9 * 3600;
        until(e, t, Due);
        e.go(t);
        uint8_t ev = 0;
        int n = 0;
        for (; n < 40 && !(ev & BurstDone); n++, t += 10) ev |= e.tick(t, 0, S, how == 0 ? 17 : how == 1 && n % 4 == 3 ? 68 : 0, how == 2 ? 10 : 0);
        assert((ev & BurstDone) && n >= 8 && n <= 12 && e.taken == 1 && e.sitMin() == 0);
        assert(e.cell((t - 10) / 600) == 1);
    }
    Clock f;  // walking off starts the break from steps alone
    uint32_t t = 9 * 3600;
    until(f, t, Due);
    assert(f.tick(t, 0, S, 16) == BurstStart);

    Clock g;  // fidgeting is not a break
    t = 9 * 3600;
    until(g, t, Due);
    g.go(t);
    for (int i = 0; i < 12; i++, t += 10) assert(g.tick(t, 0, S, i % 4 == 0 ? 2 : 0) == 0);
    assert(g.filled < 2);
}

static void reviewed() {
    Clock e;  // ten steps are not a break
    uint32_t t = 9 * 3600;
    run(e, t, 150, S);
    e.tick(t, 0, S, 10);
    t += 10;
    for (int i = 0; i < 3; i++, t += 60) e.tick(t + 50, 0, S);
    assert(e.breaks == 0 && e.sitMin() >= 25);

    Clock g;  // a break needs about 130 steps
    t = 9 * 3600;
    until(g, t, Due);
    g.go(t);
    int steps = 0;
    for (; g.burstOn; t += 10) g.tick(t, 0, S, 16), steps += 16;
    assert(steps >= 128 && steps <= 144 && g.taken == 1);

    Clock j;  // jumping hard fools the touch sensor
    t = 9 * 3600;
    until(j, t, Due);
    j.go(t);
    uint8_t ev = 0;
    for (int i = 0; i < 12 && j.burstOn; i++, t += 10) ev |= j.tick(t, 0, i ? N : S, 0, i ? 10 : 0);
    assert((ev & BurstDone) && !(ev & Closed) && j.taken == 1);

    Clock o;  // off and on again does not ask at once
    t = 9 * 3600;
    until(o, t, Due);
    o.later(t);
    assert(run(o, t, 18, N) & Closed);
    const uint32_t on = t;
    assert(until(o, t, Due) - on >= 1700);
}

static uint32_t hard(float swing, uint32_t period) {
    Motion m;
    for (uint32_t ms = 0; ms <= 20000; ms += period) {
        const float s = std::sin(ms * 0.0126f);  // 2 Hz
        m.add(0.3f, swing * s, 9.81f + swing * s, ms);
    }
    return m.ms / 1000;
}

static void motion() {
    assert(hard(0.f, 40) == 0 && hard(0.5f, 40) == 0);  // still, typing
    assert(hard(4.f, 40) >= 18 && hard(12.f, 40) >= 18 && hard(12.f, 40) <= 20);  // marching, star jumps
    assert(hard(12.f, 10) >= 18 && hard(12.f, 80) >= 18);  // the driver may pick its own rate
    assert(hard(12.f, 500) == 0);  // too few samples to judge
}

int main() {
    parity(10, 1);
    parity(60, 2);
    window();
    customWindow();
    reminderAndMissed();
    snooze();
    lunchCredit();
    burst();
    burstTimeout();
    walkInSnooze();
    breakThreshold();
    longestSit();
    cells();
    midnight();
    movedBeatsMissed();
    resume();
    noData();
    clockChanges();
    otherMovement();
    reviewed();
    motion();
    puts("day_test ok");
}
