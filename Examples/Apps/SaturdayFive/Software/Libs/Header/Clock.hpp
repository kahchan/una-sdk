#ifndef CLOCK_HPP
#define CLOCK_HPP

#include <cstdint>
#include <cstdlib>
#include <ctime>

#include "Calendar.hpp"
#include "SDK/Kernel/Kernel.hpp"

// The two clocks. In the simulator FIVE_SIM_TIME=<unix seconds> sets the date at the start of the program, and
// FIVE_SIM_SPEED=<n> makes the service's clock run n times faster (with a GPS replay squeezed by the same number).
namespace Five {

#ifdef FIVE_SIM
inline std::time_t &simTime() { static std::time_t t = std::getenv("FIVE_SIM_TIME") ? std::atoll(std::getenv("FIVE_SIM_TIME")) : 0; return t; }
inline uint32_t simSpeed() { static const uint32_t n = std::getenv("FIVE_SIM_SPEED") ? std::strtoul(std::getenv("FIVE_SIM_SPEED"), nullptr, 10) : 1; return n; }

inline std::time_t utc()
{
    static const std::time_t start = std::time(nullptr);
    return simTime() ? simTime() + std::time(nullptr) - start : std::time(nullptr);
}
inline uint32_t nowMs(const SDK::Kernel &kernel) { return kernel.sys.getTimeMs() * simSpeed(); }
inline uint32_t waitMs(uint32_t ms) { return ms ? (ms + simSpeed() - 1) / simSpeed() : 0; }
#else
inline std::time_t utc() { return std::time(nullptr); }
inline uint32_t nowMs(const SDK::Kernel &kernel) { return kernel.sys.getTimeMs(); }
constexpr uint32_t waitMs(uint32_t ms) { return ms; }
#endif

// The local day.
inline int32_t today()
{
    const std::time_t t = utc();
    std::tm tm{};
#ifdef _WIN32
    localtime_s(&tm, &t);
#else
    localtime_r(&t, &tm);
#endif
    return dayOf(tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
}

} // namespace Five

#endif // CLOCK_HPP
