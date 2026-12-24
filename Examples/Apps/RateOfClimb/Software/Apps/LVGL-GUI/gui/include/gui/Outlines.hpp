#ifndef OUTLINES_HPP
#define OUTLINES_HPP

#include <cstdint>

#include "Peaks.hpp"

constexpr int kOutlineWidth = 208;

struct Outline {
    uint8_t tall;                         // pixels at 255
    uint8_t summit;                       // its column
    uint8_t height[3][kOutlineWidth];     // the skyline, the middle and the near ground
};

extern const Outline kOutline[Roc::kPeaks];

#endif // OUTLINES_HPP
