#undef NDEBUG  // asserts wrap calls that tick the engine
#include <cassert>
#include <cstdio>
#include "Day.hpp"

using namespace intermezzo;
constexpr Activity S = Activity::Still, W = Activity::Walking;

static uint8_t run(Engine& e, uint32_t& t, int n, Activity a, uint8_t wd = 0) {
    uint8_t ev = 0;
    for (int i = 0; i < n; i++, t += 10) ev |= e.tick(t, wd, a);
    return ev;
}
static uint8_t one(Engine& e, uint32_t& t, Activity a = S) { return run(e, t, 1, a); }

// Time of the first tick that raises ev; t is left one tick after it.
static uint32_t until(Engine& e, uint32_t& t, uint8_t ev, Activity a = S) {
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
    Engine e;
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
    Engine e;
    uint32_t t = 6 * 3600;
    assert(run(e, t, (9 * 3600 - t) / 10, S) == 0);
    assert(until(e, t, Due) == 9 * 3600 + 40 * 60);  // sit counts only inside the window: 40 min cap after 09:00

    Engine sat;
    t = 9 * 3600;
    assert(run(sat, t, 51 * 90, S, 5) == 0);
    t = 9 * 3600;
    assert(run(sat, t, 51 * 90, S, 6) == 0);

    Engine eve;
    t = 17 * 3600 + 1800;
    assert(run(eve, t, 360, S) == 0);
}

static void customWindow() {
    Engine e;
    e.window = {28, 60, false};  // 07:00-15:00
    uint32_t t = 6 * 3600;
    assert(run(e, t, 360, S) == 0);
    const uint32_t due = until(e, t, Due);
    assert(due >= 7 * 3600 + 1800 && due < 8 * 3600);
    Engine late;
    late.window = e.window;
    t = 15 * 3600;
    assert(run(late, t, 360 * 4, S) == 0);

    Engine sat;
    sat.window.everyDay = true;
    t = 9 * 3600;
    assert(run(sat, t, 360, S, 5) & Due);
    Engine mon;
    t = 9 * 3600;
    assert(run(mon, t, 360 * 8, S, 5) == 0);

    Engine closed;  // the window moves under an open prompt
    t = 9 * 3600;
    until(closed, t, Due);
    assert(closed.prompt);
    closed.window = {20, 38, false};
    assert(one(closed, t) == Closed && !closed.prompt && closed.taken == 0 && closed.cell((t - 10) / 600) != 2);
}

static void reminderAndMissed() {
    Engine e;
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
    Engine e;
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

    Engine f;
    t = 9 * 3600;
    until(f, t, Due);
    f.later(t);
    until(f, t, Due);
    assert(run(f, t, 89, S) == 0);  // no Reminder after a snoozed Due: 2 unasked taps at most
}

static void burstTimeout() {
    Engine e;
    uint32_t t = 9 * 3600;
    until(e, t, Due);
    assert(e.go(t) == BurstStart);
    run(e, t, 5, W);  // 5 pins, then stops
    const uint8_t ev = run(e, t, 61, S);
    assert(ev == (Closed | Missed) && !e.prompt && !(ev & Reminder));
}

static void walkInSnooze() {
    Engine e;
    uint32_t t = 9 * 3600;
    until(e, t, Due);
    e.later(t);
    assert(run(e, t, 85, S) == 0);
    assert(!(run(e, t, 8, W) & Due));  // the snooze ends mid-burst: no second Due
}

static void lunchCredit() {
    uint32_t got[2];
    for (int credit = 0; credit < 2; credit++) {
        Engine e;
        e.rules.lunchCredit = credit;
        uint32_t t = 9 * 3600;
        run(e, t, 60, W);
        got[credit] = until(e, t, Due);
    }
    assert(got[0] == 9 * 3600 + 50 * 60);
    assert(got[1] == 10 * 3600 + 5 * 60);
}

static void burst() {
    Engine e;
    uint32_t t = 9 * 3600;
    assert(e.go(t) == BurstStart && e.go(t) == 0);
    assert(run(e, t, 9, W) == 0);
    assert(e.slot(7) && !e.slot(8));
    assert(one(e, t, W) == BurstDone && !e.burstOn);

    Engine g;
    t = 9 * 3600;
    g.go(t);
    assert(run(g, t, 4, W) == 0 && run(g, t, 5, S) == 0 && run(g, t, 5, W) == 0);
    assert(one(g, t, W) == BurstDone);

    Engine d;
    t = 9 * 3600;
    d.go(t);
    assert(run(d, t, 60, S) == 0 && d.burstOn);
    assert(one(d, t) == Closed && !d.burstOn);
}

static void breakThreshold() {
    Engine e;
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
    Engine e;
    uint32_t t = 9 * 3600;
    run(e, t, 510 * 6 + 1, S);  // ticks 09:00:00 .. 17:30:00; every prompt ignored
    assert(e.longestMin() == 510 && e.prompts > 1);
}

static void cells() {
    Engine e;
    uint32_t t = 9 * 3600;
    run(e, t, 3, W);
    run(e, t, 57, S);
    run(e, t, 2, W);
    assert(e.cell(54) == 1 && raw(e, 54) == 1);
    assert(e.cell(53) == 0 && e.cell(55) == 0);  // 20 s is not enough
    for (int i = 0; i < Engine::Cells; i++) assert(e.cell(i) == raw(e, i));
}

static void midnight() {
    Engine e;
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
    Engine e;
    uint32_t t = 9 * 3600;
    const uint32_t due = until(e, t, Due);
    run(e, t, 5, W);  // 40 s of walking in the prompt's cell, short of a break
    assert(e.cell(due / 600) == 1);
    until(e, t, Missed);
    assert(e.cell(due / 600) == 1);
}

static void resume() {
    Engine e;
    uint32_t t = 9 * 3600;
    run(e, t, 30, S);
    const uint32_t sit = e.sitMin();
    e.resume();
    t += 3600;
    assert(run(e, t, 1, S) == 0 && e.sitMin() == sit);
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
    puts("day_test ok");
}
