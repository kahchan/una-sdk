#include "Log.hpp"

#include <algorithm>
#include <cmath>

namespace Roc {

namespace {
// Climbs this close together, in minutes, share a line in the day.
constexpr int kJoinFoot = 5, kJoinLift = 10;
}

Day &Log::open(int32_t d)
{
    Day &x = day[index(d)];
    if (x.day != d) {
        x = Day();
        x.day = d;
    }
    today = d;
    return x;
}

uint32_t Log::week() const
{
    uint32_t dm = 0;
    for (int i = 0; i < kDays; ++i) {
        const Day *x = find(today - i);
        dm += x ? x->dm : 0;
    }
    return dm;
}

void Log::count(Day &x, uint32_t dm)
{
    x.dm += dm;
    total += dm;
}

void Log::uncount(Day &x, uint32_t dm)
{
    x.dm -= std::min(dm, x.dm);
    total -= std::min(dm, total);
}

bool Log::climbPeaks()
{
    const uint8_t before = reached;
    while (reached < kPeaks && climbed() >= kPeak[reached].metres * 10u) {
        ++reached;
    }
    return reached != before;
}

bool Log::add(const Gain &gain, int32_t d, uint16_t minute)
{
    Day &x = open(d);
    const Row::Kind kind = gain.kind == Gain::LIFT ? Row::LIFT : gain.held ? Row::HELD : Row::FOOT;
    const uint32_t dm = static_cast<uint32_t>(std::lround(std::max(gain.metres, 0.f) * 10));

    // The newest line of this kind, when it is recent or when these metres go on with it.
    Row *line = nullptr;
    for (int i = x.count - 1; i >= 0 && !line; --i) {
        line = x.row[i].kind == kind ? &x.row[i] : nullptr;
    }
    const bool last = line && line == &x.row[x.count - 1];
    const int gap = line ? minute - line->minute : 0;
    const bool joins = last && (!gain.fresh || (gap >= 0 && gap <= (kind == Row::LIFT ? kJoinLift : kJoinFoot)));
    if (!joins || line->dm + dm > 0xFFFF) {
        if (x.count == Day::kRows) {
            // Full: the smallest lift goes first. A counted climb is never lost, it joins the newest one.
            int least = -1;
            for (int i = 0; i < x.count; ++i) {
                if (x.row[i].kind == Row::LIFT && (least < 0 || x.row[i].dm < x.row[least].dm)) {
                    least = i;
                }
            }
            if (least >= 0) {
                std::copy(x.row + least + 1, x.row + x.count, x.row + least);
                --x.count;
                line = nullptr;
            } else if (kind == Row::LIFT) {
                return false;
            }
        } else {
            line = nullptr;
        }
        if (!line && x.count < Day::kRows) {
            line = &x.row[x.count++];
            *line = Row();
            line->minute = minute;
            line->kind = kind;
        }
    }
    if (line) {
        line->dm = static_cast<uint16_t>(std::min<uint32_t>(line->dm + dm, 0xFFFF));
    }
    if (kind != Row::FOOT) {
        return false;
    }
    count(x, dm);
    return climbPeaks();
}

bool Log::toggle(int32_t d, uint8_t row, uint16_t minute)
{
    Day &x = day[index(d)];
    if (x.day != d || row >= x.count || x.row[row].minute != minute) {
        return false;
    }
    Row &r = x.row[row];
    switch (r.kind) {
        case Row::FOOT:  r.kind = Row::OFF;   uncount(x, r.dm); break;
        case Row::OFF:   r.kind = Row::FOOT;  count(x, r.dm);   break;
        case Row::LIFT:  r.kind = Row::ADDED; count(x, r.dm);   break;
        case Row::ADDED: r.kind = Row::LIFT;  uncount(x, r.dm); break;
        case Row::HELD:  break;
    }
    return climbPeaks();
}

bool Log::settle()
{
    for (Day &x : day) {
        for (int i = 0; i < x.count; ++i) {
            if (x.row[i].kind == Row::HELD) {
                x.row[i].kind = Row::FOOT;
                count(x, x.row[i].dm);
            }
        }
    }
    return climbPeaks();
}

bool Log::nextLap()
{
    if (!lapDone()) {
        return false;
    }
    lapStart += kPeak[kPeaks - 1].metres * 10u;
    ++lap;
    reached = shown = 0;
    return climbPeaks();
}

} // namespace Roc
