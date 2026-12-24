#ifndef STORE_HPP
#define STORE_HPP

#include "SDK/Kernel/Kernel.hpp"

#include <cstdint>
#include <cstdio>
#include <type_traits>

#include "Calendar.hpp"
#include "Route.hpp"
#include "Run.hpp"

// What the app keeps. The service writes these files; the GUI only reads them, after a snapshot says they changed.
namespace Five {

constexpr uint8_t  kWeeks = 53;
constexpr uint8_t  kCourses = 32;
constexpr uint8_t  kNames = 4;        // courses the phone app can name
constexpr uint8_t  kNameMax = 12;
constexpr uint8_t  kIdMax = 9;        // A and up to 8 digits
constexpr uint16_t kNoCourse = 0;     // course numbers start at 1 and are never used again

struct Week {
    uint16_t course = kNoCourse;
    uint16_t secs = 0;                // 0: not inked
    int32_t  day = 0;
    Line     line;

    bool inked() const { return secs != 0; }
};

struct Year {
    static constexpr uint32_t kMagic = 0x59354631;
    uint32_t magic = kMagic;
    int16_t  year = 0;
    uint16_t spare = 0;
    Week     week[kWeeks];
};

struct Course {
    uint16_t number = kNoCourse;
    Geo      start;
    Fit      fit;
    int32_t  lastDay = 0;
    Slot     lastSlot = {0, 0};       // its track file
    Splits   last, best;
};

struct Courses {
    static constexpr uint32_t kMagic = 0x43354632;
    uint32_t magic = kMagic;
    uint16_t made = 0;                // the highest number so far
    uint16_t spare = 0;
    Course   c[kCourses];

    Course *find(uint16_t number)
    {
        for (Course &x : c) {
            if (number != kNoCourse && x.number == number) {
                return &x;
            }
        }
        return nullptr;
    }
};

enum class Rival : uint8_t { NONE, LAST, BEST, TARGET };

struct State {
    static constexpr uint32_t kMagic = 0x53354633;
    uint32_t magic = kMagic;
    uint8_t  seen = 0;                // the first-open animation was shown
    Rival    rival = Rival::LAST;     // the runner's last choice
    uint16_t target = 1800;           // seconds
    char     id[kIdMax + 1] = {};
    char     name[kNames][kNameMax + 1] = {};
    Slot     lastSlot = {0, 0};       // of the last inked run; it pencils the weeks to come
    Week     last;
};

// A finished run that is not inked yet, so that a flat battery on the finish line does not lose it.
struct Pending {
    static constexpr uint32_t kMagic = 0x50354634;
    uint32_t magic = 0;
    int32_t  day = 0;
    uint16_t course = kNoCourse;      // recognised at the start
    bool     hasOrigin = false;
    Geo      origin;
    Splits   splits;
    Track    track;
};

// A run on its way, saved now and then: the watch may restart.
struct Going {
    static constexpr uint32_t kMagic = 0x47354636;
    uint32_t magic = kMagic;
    uint32_t elapsed = 0;             // ms, when this was saved
    int64_t  utc = 0;                 // ... and the time of day then, in seconds
    int32_t  day = 0;
    uint16_t course = kNoCourse;
    uint8_t  split = 0;
    bool     hasPlace = false;
    Run      run;
};

// Runs that the runner kept but that are not in the rosette, the newest first. Each has a track file of its own.
struct KeptRun { int32_t day = 0; uint16_t secs = 0, metres = 0; };
struct Kept {
    static constexpr uint32_t kMagic = 0x4B354637;
    static constexpr uint8_t kMax = 20;
    uint32_t magic = kMagic;
    uint8_t  count = 0;
    KeptRun  run[kMax];
};

struct TrackFile {
    static constexpr uint32_t kMagic = 0x54354635;
    uint32_t magic = kMagic;
    Track    track;
};

constexpr const char *kDir = "Data";
constexpr const char *kStatePath = "Data/state.bin", *kCoursesPath = "Data/courses.bin", *kPendingPath = "Data/pending.bin";
constexpr const char *kGoingPath = "Data/going.bin", *kKeptPath = "Data/others.bin";

struct Path {
    char s[32];
    static Path year(int y) { Path p; std::snprintf(p.s, sizeof p.s, "Data/y%d.bin", y); return p; }
    static Path track(Slot k) { Path p; std::snprintf(p.s, sizeof p.s, "Data/t%d_%02d.bin", k.year, k.week); return p; }
    static Path kept(const KeptRun &r) { Path p; std::snprintf(p.s, sizeof p.s, "Data/k%d_%u.bin", static_cast<int>(r.day), r.secs); return p; }
};

bool readFile(const SDK::Kernel &kernel, const char *path, void *data, size_t size);
bool writeFile(const SDK::Kernel &kernel, const char *path, const void *data, size_t size);

// A file that is missing, cut short or from another version leaves `out` alone.
template <typename T> bool load(const SDK::Kernel &kernel, const char *path, T &out)
{
    static_assert(std::is_trivially_copyable_v<T>);
    uint32_t magic = 0;
    return readFile(kernel, path, &magic, sizeof magic) && magic == T::kMagic && readFile(kernel, path, &out, sizeof out);
}
template <typename T> bool save(const SDK::Kernel &kernel, const char *path, const T &data)
{
    static_assert(std::is_trivially_copyable_v<T>);
    return writeFile(kernel, path, &data, sizeof data);
}

} // namespace Five

#endif // STORE_HPP
