#ifndef PEAKS_HPP
#define PEAKS_HPP

#include <cstdint>

namespace Roc {

struct Peak { const char *name; const char *dial; uint16_t metres; };   // dial: the name on the dial

constexpr uint8_t kPeaks = 15, kVenus = 11, kMars = 12;                  // the first one on each planet
constexpr Peak kPeak[kPeaks] = {
    {"RANGITOTO", "RANGITOTO", 260},
    {"TE MATA", "TE MATA", 399},
    {"TE AROHA", "TE AROHA", 952},
    {"HIKURANGI", "HIKURANGI", 1754},
    {"NGAURUHOE", "NGAURUHOE", 2287},
    {"TARANAKI", "TARANAKI", 2518},
    {"RUAPEHU", "RUAPEHU", 2797},
    {"AORAKI", "AORAKI", 3724},
    {"KILIMANJARO", "KILIMANJARO", 5895},
    {"ACONCAGUA", "ACONCAGUA", 6961},
    {"EVEREST", "EVEREST", 8849},
    {"MAXWELL MONTES", "MAXWELL, VENUS", 11000},
    {"ELYSIUM MONS", "ELYSIUM, MARS", 13900},
    {"ASCRAEUS MONS", "ASCRAEUS, MARS", 18200},
    {"OLYMPUS MONS", "OLYMPUS, MARS", 21287},
};

} // namespace Roc

#endif // PEAKS_HPP
