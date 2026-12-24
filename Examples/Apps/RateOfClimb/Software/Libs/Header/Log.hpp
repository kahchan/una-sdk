#ifndef LOG_HPP
#define LOG_HPP

#include <cstdint>

#include "Climb.hpp"
#include "Peaks.hpp"

// The metres that are kept: the last seven days, their climbs, and the way up the peaks. No SDK includes.
// All heights here are in decimetres.
namespace Roc {

struct Row {
    enum Kind : uint8_t {
        FOOT,       // counted
        OFF,        // ... and taken off by hand
        LIFT,       // not counted
        ADDED,      // ... and counted by hand
        HELD,       // counted when the weather settles
    };
    uint16_t minute = 0;             // of the day
    uint16_t dm = 0;
    Kind     kind = FOOT;

    bool counts() const { return kind == FOOT || kind == ADDED; }
};

struct Day {
    static constexpr uint8_t kRows = 20;
    int32_t  day = 0;                // since 1 January 1970, local
    uint32_t dm = 0;
    uint8_t  count = 0;
    Row      row[kRows];             // the oldest first
};

struct Log {
    static constexpr uint32_t kMagic = 0x524F4331;
    static constexpr uint8_t kDays = 7;

    uint32_t magic = kMagic;
    uint32_t total = 0;              // since the first day
    uint32_t lapStart = 0;           // the total at the start of this lap
    uint16_t lap = 1;
    uint8_t  reached = 0, shown = 0; // peaks of this lap; shown: with their poster seen
    bool     seen = false;           // the first-open screen
    int32_t  today = 0;
    Day      day[kDays];             // day d is at d % kDays

    const Day *find(int32_t d) const { const Day &x = day[index(d)]; return x.day == d ? &x : nullptr; }
    uint32_t climbed() const { return total > lapStart ? total - lapStart : 0; }   // in this lap
    uint32_t week() const;
    bool lapDone() const { return reached == kPeaks && shown == kPeaks; }

    // Returns true when a peak was reached.
    bool add(const Gain &gain, int32_t d, uint16_t minute);
    bool toggle(int32_t d, uint8_t row, uint16_t minute);   // minute: of the row the wearer saw
    bool settle();                   // the weather is quiet again: count what was held
    bool nextLap();

private:
    static uint8_t index(int32_t d) { return static_cast<uint8_t>((d % kDays + kDays) % kDays); }
    Day &open(int32_t d);
    void count(Day &x, uint32_t dm);
    void uncount(Day &x, uint32_t dm);
    bool climbPeaks();
};

} // namespace Roc

#endif // LOG_HPP
