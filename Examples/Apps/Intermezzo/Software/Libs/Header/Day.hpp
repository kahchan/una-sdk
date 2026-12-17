#pragma once
#include <cstdint>

namespace intermezzo {

enum class Activity : uint8_t { Still, Walking, Running, Unknown };
enum Event : uint8_t { Due = 1, Reminder = 2, BurstStart = 4, BurstDone = 8, Missed = 16, Closed = 32 };

struct Rules {
    uint32_t due = 1800, snap = 600, creditDue = 2700;
    uint32_t breakMove = 60, creditMove = 600;
    uint32_t reminder = 300, later = 900, missed = 900, burstTimeout = 600, pin = 10;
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

// All times are seconds of day. Elapsed time is charged to the previous tick's activity.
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

    void resume() { started = false; }  // a restart gap is no data, not sitting

    uint8_t go(uint32_t sec) { return burstOn ? 0 : startBurst(sec); }

    uint8_t later(uint32_t sec) {
        if (!prompt || snoozed) return 0;
        if (snoozes >= rules.maxSnoozes) return miss();
        ++snoozes;
        snoozed = reminded = true;  // the Due after a snooze is the one tap you asked for; no Reminder follows
        snoozeEnd = sec + rules.later;
        return 0;
    }

    uint8_t tick(uint32_t sec, uint8_t weekday, Activity a) {
        // ponytail: a smaller secOfDay means a new day; DST or a clock change also resets. Pass a day number later.
        if (started && sec < last) reset();
        const uint32_t dt = started ? sec - last : 0;
        const bool atSlot = started && (sec + 600) / 1800 != (last + 600) / 1800;  // crossed :20 or :50
        const bool in = window.contains(sec, weekday);
        const bool moving = a == Activity::Walking || a == Activity::Running;
        const uint8_t c = sec / 600;
        if (!started) curCell = c;
        started = true;
        last = sec;
        uint8_t ev = 0;

        if (prevMoving) {
            run += dt;
            cellMove += dt;
            burstMove += dt;
            if (run >= rules.creditMove) credit = rules.lunchCredit;
        } else {
            run = 0;
            if (wasIn) sit += dt, still += dt;  // ponytail: Unknown counts as still
        }
        if (cellMove >= 30 && !cell(curCell)) set(curCell, 1);
        if (c != curCell) { curCell = c; cellMove = 0; }
        prevMoving = moving;
        wasIn = in;

        if (moving && prompt && !burstOn) ev |= startBurst(sec);
        if (burstOn) {
            filled = burstMove / rules.pin;
            if (filled >= rules.doneSlots) {
                burstOn = false;
                ev |= BurstDone;
                if (sit >= rules.breakMove || prompt) brk(in);
            } else if (sec - burstSec >= rules.burstTimeout) {
                burstOn = false;
                ev |= Closed | (prompt ? miss() : 0);  // the break ended unfinished: missed, not a prompt that comes back empty
            }
        }
        // ponytail: breakMove also gates a new break, so sensor flicker (walk, one still sample, walk) counts once; tune on device
        if (run >= rules.breakMove && (sit >= rules.breakMove || prompt)) brk(in);

        if (prompt && !in) {
            prompt = false;
            ev |= Closed;
        } else if (prompt) {
            if (snoozed) {
                if (sec >= snoozeEnd && !burstOn) {
                    snoozed = false;
                    dueSec = sec;
                    ev |= Due;
                }
            } else if (!burstOn) {
                if (sec - dueSec >= rules.missed) ev |= miss();
                else if (!reminded && sec - dueSec >= rules.reminder) { reminded = true; ev |= Reminder; }
            }
        }

        const uint32_t th = credit ? rules.creditDue : rules.due;
        if (in && !prompt && !moving && sit >= th && (atSlot || sit >= th + rules.snap)) {
            prompt = true;
            snoozed = reminded = credit = false;
            snoozes = 0;
            dueSec = sec;
            promptCell = c;
            ++prompts;
            ev |= Due;
        }
        if (still > longest) longest = still;
        return ev;
    }

private:
    bool started = false, reminded = false, credit = false, prevMoving = false, wasIn = false;
    uint8_t promptCell = 0, curCell = 0;
    uint16_t cellMove = 0;
    uint32_t last = 0, run = 0, dueSec = 0, snoozeEnd = 0, burstSec = 0, burstMove = 0;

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
    uint8_t startBurst(uint32_t sec) {
        burstOn = true;
        burstSec = sec;
        burstMove = 0;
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
