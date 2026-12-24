#ifndef CLOCK_HPP
#define CLOCK_HPP

#include <cstdint>
#include <cstdlib>
#include <ctime>

// The time of day. In the simulator ROC_SIM_TIME=<unix seconds> sets it at the start of the program.
namespace Roc {

#ifdef ROC_SIM
inline std::time_t &simTime() { static std::time_t t = std::getenv("ROC_SIM_TIME") ? std::atoll(std::getenv("ROC_SIM_TIME")) : 0; return t; }
inline std::time_t utc()
{
    static const std::time_t start = std::time(nullptr);
    return simTime() ? simTime() + std::time(nullptr) - start : std::time(nullptr);
}
#else
inline std::time_t utc() { return std::time(nullptr); }
#endif

constexpr int32_t dayOf(int y, int m, int d)   // since 1 January 1970; m 1..12
{
    y -= m <= 2;
    const int era = y / 400, yoe = y - era * 400;
    const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    return era * 146097 + yoe * 365 + yoe / 4 - yoe / 100 + doy - 719468;
}
constexpr int weekday(int32_t day) { return (day % 7 + 11) % 7; }   // 0: Sunday

struct Moment { int32_t day; uint16_t minute; };

inline Moment here()
{
    const std::time_t t = utc();
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return {dayOf(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday), static_cast<uint16_t>(tm.tm_hour * 60 + tm.tm_min)};
}

} // namespace Roc

#endif // CLOCK_HPP
