#pragma once

#include <cstddef>
#include <cstdint>

#include "Schedule.hpp"

namespace Shuttle {

constexpr uint8_t kHistoryMax = 10;

struct Result {
    uint8_t year;    // since 2000
    uint8_t month;   // 1-12
    uint8_t day;
    uint8_t level;
    uint8_t shuttle;
    uint8_t hr;      // reserved for a later version, always 0
};

// The last kHistoryMax results, newest first.
class History {
public:
    static constexpr size_t kFileSize = 2 + kHistoryMax * sizeof(Result) + 1;   // version, count, slots, sum
    static constexpr uint8_t kVersion = 1;

    void add(const Result& r) {
        for (uint8_t i = kHistoryMax - 1; i > 0; --i) r_[i] = r_[i - 1];
        r_[0] = r;
        if (n_ < kHistoryMax) ++n_;
    }

    uint8_t size() const { return n_; }
    const Result& operator[](uint8_t i) const { return r_[i]; }

    void encode(uint8_t* out) const {
        out[0] = kVersion;
        out[1] = n_;
        for (uint8_t i = 0; i < kHistoryMax; ++i) {
            uint8_t* p = out + 2 + i * sizeof(Result);
            p[0] = r_[i].year; p[1] = r_[i].month; p[2] = r_[i].day;
            p[3] = r_[i].level; p[4] = r_[i].shuttle; p[5] = r_[i].hr;
        }
        out[kFileSize - 1] = sum(out);
    }

    // A bad file (size, version, sum, or a date or level the GUI cannot draw) leaves the history empty.
    bool decode(const uint8_t* in, size_t size) {
        *this = History();
        if (size != kFileSize || in[0] != kVersion || in[1] > kHistoryMax || in[kFileSize - 1] != sum(in)) return false;
        for (uint8_t i = 0; i < in[1]; ++i) {
            const uint8_t* p = in + 2 + i * sizeof(Result);
            if (p[1] < 1 || p[1] > 12 || p[2] < 1 || p[2] > 31 || p[3] < 1 || p[3] > kLevels) return false;
            r_[i] = {p[0], p[1], p[2], p[3], p[4], p[5]};
        }
        n_ = in[1];
        return true;
    }

private:
    static uint8_t sum(const uint8_t* b) {
        uint8_t s = 0;
        for (size_t i = 0; i < kFileSize - 1; ++i) s = uint8_t(s + b[i]);
        return s;
    }

    Result r_[kHistoryMax] = {};
    uint8_t n_ = 0;
};

} // namespace Shuttle
