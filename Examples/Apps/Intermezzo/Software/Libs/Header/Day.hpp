#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace intermezzo {

enum class Activity : uint8_t { Still, Walking, Running, Unknown, NoData };  // NoData: no sensor has reported, or the watch is off
enum Event : uint8_t { Due = 1, Reminder = 2, BurstStart = 4, BurstDone = 8, Missed = 16, Closed = 32 };

struct Rules {
    uint32_t due = 1800, snap = 600, creditDue = 2700;
    uint32_t breakMove = 60, creditMove = 600;
    uint32_t reminder = 300, later = 900, missed = 900, burstTimeout = 600, burstIdle = 120, pin = 10;
    uint32_t minSteps = 5;   // fewer in a tick are fidgeting
    uint32_t forget = 600, maxDt = 900;  // a data gap this long ends the sit; a tick this late is a gap, not sitting
    uint8_t maxSnoozes = 2, doneSlots = 9;
    bool lunchCredit = true;
};

// weekday: 0 = Mon .. 6 = Sun. from and to are quarter-hours of the day (09:00 to 17:30 by default).
struct Window {
    uint8_t from = 36, to = 70;
    bool everyDay = false;
    bool contains(uint32_t sec, uint8_t weekday) const {
        return (everyDay || weekday < 5) && sec >= from * 900u && sec < to * 900u;
    }
};

// What happened since the last tick. dt comes from the monotonic clock; sec, weekday and day are wall time.
struct Tick {
    uint32_t sec;            // second of day
    uint8_t  weekday;
    uint32_t day;            // any number that changes with the date
    uint32_t dt;             // seconds since the last tick
    Activity activity;       // from now on: it is charged at the next tick
    uint32_t steps = 0;      // steps since the last tick
    uint32_t shake = 0;      // seconds of hard movement since the last tick (Motion, only read in a break)
};

// Seconds of hard movement from raw acceleration, so star jumps or squats count as well as steps.
struct Motion {
    // Typing and standing stay well under this spread; brisk walking and jumping are over it. ponytail: tune on a watch
    static constexpr float kHard = 1.2f;   // m/s^2, standard deviation of |a| over a second

    uint32_t ms = 0;

    void add(float x, float y, float z, uint32_t at) {
        if (n && at - from >= 1000) {
            if (n >= 5 && m2 > kHard * kHard * n) ms += std::min<uint32_t>(at - from, 2000);
            n = 0;
        }
        if (!n) from = at, mean = m2 = 0;
        const float mag = std::sqrt(x * x + y * y + z * z), d = mag - mean;
        mean += d / ++n;
        m2 += d * (mag - mean);
    }

private:
    uint32_t from = 0, n = 0;
    float mean = 0, m2 = 0;
};

// Elapsed time is charged to the previous tick's activity, or to the steps and shakes that came in since.
struct Engine {
    static constexpr uint8_t Slots = 12;
    static constexpr uint8_t Cells = 144;

    Rules rules;
    Window window;

    uint32_t sit = 0;    // seconds; miss() zeroes it so the next Due is 30-40 min away
    uint32_t still = 0;  // seconds; only a break zeroes it (the "longest sit today" number)
    uint32_t longest = 0;
    uint16_t breaks = 0, prompts = 0, taken = 0;
    uint8_t log[Cells / 4] = {};  // 2 bits per 10 min cell: 0 still/no data, 1 moved, 2 missed
    bool prompt = false, snoozed = false, burstOn = false;
    uint8_t snoozes = 0;
    uint8_t filled = 0;  // ponytail: burst pins are a count (fill in order), not per-tick history

    uint8_t cell(uint8_t i) const { return (log[i >> 2] >> ((i & 3) * 2)) & 3; }
    bool slot(uint8_t i) const { return burstOn && i < filled; }
    uint32_t sitMin() const { return still / 60; }
    uint32_t longestMin() const { return longest / 60; }

    void resume() { started = burstOn = false; }  // a restart gap is no data, not sitting

    // since: seconds from the last tick to the key press
    uint8_t go(uint32_t since) {
        reminded = true;  // the wearer answered, so no Reminder follows even if the break stalls
        return burstOn ? 0 : startBurst(up + since);
    }

    uint8_t later(uint32_t since) {
        if (!prompt || snoozed) return 0;
        if (snoozes >= rules.maxSnoozes) return miss();
        ++snoozes;
        snoozed = reminded = true;  // the Due after a snooze is the one tap you asked for; no Reminder follows
        snoozeEnd = up + since + rules.later;
        return 0;
    }

    uint8_t tick(const Tick &k) {
        uint8_t ev = 0;
        if (started && k.day != day) {
            if (prompt || burstOn) ev |= Closed;
            reset();
        }
        const uint32_t dt = started ? k.dt : 0;
        const bool atSlot = started && (k.sec + 600) / 1800 != (last + 600) / 1800;  // crossed :20 or :50
        const bool in = window.contains(k.sec, k.weekday);
        const uint32_t stepSec = k.steps >= rules.minSteps ? stepsToSec(k.steps) : 0;
        const bool stepping = stepSec && stepSec * 2 >= dt;
        const bool data = k.activity != Activity::NoData;
        const bool moving = data && (k.activity == Activity::Walking || k.activity == Activity::Running || stepping);
        const uint8_t c = k.sec / 600;
        if (!started) curCell = c;
        started = true;
        day = k.day;
        last = k.sec;
        up += dt;

        if (dt && dt < rules.maxDt && prevData) {
            gap = 0;
            // the sources overlap, so the best one counts, never the sum
            const uint32_t moved = std::min(dt, std::max({prevMoving ? dt : 0, stepSec, k.shake}));
            if (moved && moved * 2 >= dt) {
                run += moved;
                if (run >= rules.creditMove) credit = rules.lunchCredit;
            } else {
                run = 0;
                if (wasIn) sit += dt, still += dt;  // ponytail: Unknown counts as still
            }
            cellMove += moved;
            burstMove += prevMoving ? dt : 0;
        } else if (dt) {
            run = 0;
            gap += dt;
            if (gap >= rules.forget) sit = still = 0;
        }
        burstSteps += k.steps;
        burstShake += k.shake;
        if (cellMove >= 30 && !cell(curCell)) set(curCell, 1);
        if (c != curCell) { curCell = c; cellMove = 0; }
        prevMoving = data && (k.activity == Activity::Walking || k.activity == Activity::Running);  // steps are charged already
        prevData = data;
        wasIn = in;

        if (moving && prompt && !burstOn) ev |= startBurst(up);
        if (burstOn) {
            // late step batches still count: the pins come from totals, not from the rate in one tick
            const uint32_t pins = std::max({burstMove, stepsToSec(burstSteps), burstShake}) / rules.pin;
            if (pins > filled) filled = std::min<uint32_t>(pins, Slots), pinSec = up;
            if (filled >= rules.doneSlots) {
                burstOn = false;
                ev |= BurstDone;
                set(curCell, 1);  // a finished break always shows
                if (sit >= rules.breakMove || prompt) brk(in);
            } else if (up - burstSec >= rules.burstTimeout) {
                burstOn = false;
                ev |= Closed | (prompt ? miss() : 0);  // the break ended unfinished: missed, not a prompt that comes back empty
            } else if (up - pinSec >= rules.burstIdle) {
                burstOn = false;
                ev |= Closed;  // stalled: the prompt stays open, and moving again starts a new break
            }
        }
        // ponytail: breakMove also gates a new break, so sensor flicker (walk, one still sample, walk) counts once; tune on device
        if (run >= rules.breakMove && (sit >= rules.breakMove || prompt)) brk(in);

        // the window closed, or the watch came off; in a break, jumping can fool the touch sensor, so only the stall limit ends it
        if (prompt && (!in || (gap >= rules.breakMove && !burstOn))) {
            prompt = burstOn = false;
            sit = 0;   // putting the watch back on is not a reason to ask again
            ev |= Closed;
        } else if (prompt) {
            if (snoozed) {
                if (up >= snoozeEnd && !burstOn) {
                    snoozed = false;
                    dueSec = up;
                    ev |= Due;
                }
            } else if (!burstOn) {
                if (up - dueSec >= rules.missed) ev |= miss();
                else if (!reminded && up - dueSec >= rules.reminder) { reminded = true; ev |= Reminder; }
            }
        }

        const uint32_t th = credit ? rules.creditDue : rules.due;
        if (in && data && !prompt && !burstOn && !moving && sit >= th && (atSlot || sit >= th + rules.snap)) {
            prompt = true;
            snoozed = reminded = credit = false;
            snoozes = 0;
            dueSec = up;
            promptCell = c;
            ++prompts;
            ev |= Due;
        }
        if (still > longest) longest = still;
        return ev;
    }

private:
    bool started = false, reminded = false, credit = false, prevMoving = false, prevData = false, wasIn = false;
    uint8_t promptCell = 0, curCell = 0;
    uint16_t cellMove = 0;
    uint32_t day = 0, last = 0, up = 0;  // up: seconds of ticks so far; every timer below is on it, so the wall clock can change
    uint32_t run = 0, gap = 0, dueSec = 0, snoozeEnd = 0, burstSec = 0, pinSec = 0;
    uint32_t burstMove = 0, burstSteps = 0, burstShake = 0;

    static uint32_t stepsToSec(uint32_t steps) { return steps * 2 / 3; }  // 90 steps a minute, a slow walk

    void reset() {
        Engine e;
        e.rules = rules;
        e.window = window;
        *this = e;
    }
    void set(uint8_t i, uint8_t v) {
        const uint8_t s = (i & 3) * 2;
        log[i >> 2] = (log[i >> 2] & ~(3 << s)) | (v << s);
    }
    uint8_t startBurst(uint32_t at) {
        burstOn = true;
        burstSec = pinSec = at;
        burstMove = burstSteps = burstShake = 0;
        filled = 0;
        return BurstStart;
    }
    void brk(bool in) {
        sit = still = 0;
        credit = false;
        if (in) ++breaks;
        if (prompt) { prompt = false; ++taken; }
    }
    uint8_t miss() {
        if (!cell(promptCell)) set(promptCell, 2);   // moved wins over missed
        prompt = snoozed = credit = false;
        sit = 0;
        return Missed;
    }
};

static_assert(sizeof(Engine::log) == 36, "GUI snapshot copies 36 bytes");

}  // namespace intermezzo
