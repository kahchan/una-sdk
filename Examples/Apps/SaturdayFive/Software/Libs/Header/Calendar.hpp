#ifndef CALENDAR_HPP
#define CALENDAR_HPP

#include <cstdint>

// Days and Saturdays. No SDK includes. A day is the number of days since 1 January 1970.
namespace Five {

struct Date { int16_t year; uint8_t month, day; };   // month 1..12

constexpr int32_t dayOf(int y, int m, int d)
{
    y -= m <= 2;
    const int era = y / 400, yoe = y - era * 400;
    const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}

constexpr Date dateOf(int32_t day)
{
    const int z = day + 719468, era = z / 146097, doe = z - era * 146097;
    const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153, m = mp < 10 ? mp + 3 : mp - 9;
    return {static_cast<int16_t>(yoe + era * 400 + (m <= 2)), static_cast<uint8_t>(m), static_cast<uint8_t>(doy - (153 * mp + 2) / 5 + 1)};
}

constexpr bool isSaturday(int32_t day) { return (day + 5) % 7 == 0; }

// The place of a day on the dial: the last Saturday up to it. So Sunday to Friday can only fill a Saturday that is past.
struct Slot { int16_t year; uint8_t week; };         // week 0 is the first Saturday of the year

constexpr int32_t firstSaturday(int year)
{
    const int32_t d = dayOf(year, 1, 1);
    return d + (6 - (d + 4) % 7);
}
constexpr uint8_t saturdaysIn(int year) { return static_cast<uint8_t>((dayOf(year, 12, 31) - firstSaturday(year)) / 7 + 1); }
constexpr int32_t dayOf(Slot s) { return firstSaturday(s.year) + s.week * 7; }
constexpr Slot slotOf(int32_t day)
{
    const int32_t sat = day - (day + 5) % 7;
    const int16_t year = dateOf(sat).year;
    return {year, static_cast<uint8_t>((sat - firstSaturday(year)) / 7)};
}

} // namespace Five

#endif // CALENDAR_HPP
