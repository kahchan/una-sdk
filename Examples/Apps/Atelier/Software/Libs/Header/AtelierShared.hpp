#ifndef ATELIER_SHARED_HPP
#define ATELIER_SHARED_HPP

// The face choice shared between the Atelier clockface and the Atelier Picker app:
// ../SharedData/atelier.json = {"face": n}, 0 = rotate daily, 1..8 = a fixed face in table order.

#include "SDK/Interfaces/IFileSystem.hpp"
#include "SDK/JSON/JsonStreamReader.hpp"

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <memory>

namespace AtelierShared {

constexpr const char *kPath = "../SharedData/atelier.json";
constexpr const char *kTmpPath = "../SharedData/atelier.json.tmp";
constexpr int32_t kMaxFace = 8;

// Days since 1970-01-01 for a civil date (Hinnant's algorithm).
constexpr int32_t daysFromCivil(int32_t y, int32_t m, int32_t d)
{
    y -= m <= 2;
    const int32_t era = (y >= 0 ? y : y - 399) / 400;
    const int32_t yoe = y - era * 400;
    const int32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static_assert(daysFromCivil(1970, 1, 1) == 0, "epoch");
static_assert(daysFromCivil(2028, 3, 1) - daysFromCivil(2028, 2, 28) == 2, "leap day");
static_assert(daysFromCivil(2026, 12, 1) - daysFromCivil(2026, 11, 30) == 1, "month edge");

inline int32_t localDay(const std::tm &t)
{
    return daysFromCivil(t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);
}

// Each local day gets the next face in table order.
inline uint8_t faceForDay(int32_t daysSinceEpoch, uint8_t count)
{
    return static_cast<uint8_t>((daysSinceEpoch % count + count) % count);   // a reset clock behind UTC reads 1969
}


// One file's face, or -1 when it is missing, unreadable or out of range.
inline int32_t readFile(SDK::Interface::IFileSystem &fs, const char *path)
{
    std::unique_ptr<SDK::Interface::IFile> file = fs.file(path);
    if (!file || !file->open()) {
        return -1;
    }
    char buffer[64];
    size_t size = file->size(), read = 0;
    const bool ok = size > 0 && size <= sizeof(buffer) && file->read(buffer, size, read) && read == size;
    file->close();
    int32_t face = -1;
    SDK::JsonStreamReader json(buffer, read);
    if (!ok || !json.validate() || !json.get("face", face) || face < 0 || face > kMaxFace) {
        return -1;
    }
    return face;
}

// The choice, or -1. A failed open can also mean another app is writing it right now, so callers keep
// their last good value rather than treating -1 as "empty". The temporary is read second: a crash
// between writeFace's remove and rename leaves only that.
inline int32_t readFace(SDK::Interface::IFileSystem &fs)
{
    const int32_t face = readFile(fs, kPath);
    return face >= 0 ? face : readFile(fs, kTmpPath);
}

// Writes a temporary file and swaps it in; rename() will not replace, so the old file goes first.
inline bool writeFace(SDK::Interface::IFileSystem &fs, int32_t face)
{
    char text[24];
    const int len = std::snprintf(text, sizeof(text), "{\"face\":%d}\n", static_cast<int>(face));
    if (!fs.mkdir("../SharedData")) {
        return false;
    }
    {
        std::unique_ptr<SDK::Interface::IFile> tmp = fs.file(kTmpPath);
        size_t written = 0;
        if (!tmp || !tmp->open(true, true)) {
            return false;
        }
        const bool ok = tmp->write(text, len, written) && written == static_cast<size_t>(len) && tmp->flush();
        const bool closed = tmp->close();
        if (!ok || !closed) {
            fs.remove(kTmpPath);
            return false;
        }
    }
    if (fs.exist(kPath) && !fs.remove(kPath)) {
        fs.remove(kTmpPath);
        return false;
    }
    fs.rename(kTmpPath, kPath);
    return readFace(fs) == face;   // after a failed rename the temporary still holds the choice
}

} // namespace AtelierShared

#endif // ATELIER_SHARED_HPP
