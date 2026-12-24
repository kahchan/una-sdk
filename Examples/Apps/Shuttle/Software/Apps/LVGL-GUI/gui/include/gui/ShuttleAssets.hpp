#ifndef SHUTTLE_ASSETS_HPP
#define SHUTTLE_ASSETS_HPP

#include <cstdint>

struct Sprite { uint8_t w; uint8_t h; uint16_t n; const uint8_t* runs; };   // n pairs of (ABGR2222 code, length), row by row
struct HandImage { uint16_t w; uint16_t h; int16_t pivotX; int16_t pivotY; const uint8_t* px; };   // RGB565 plane then A8 plane
struct Glyph { Sprite s; float adv; float dx; };   // dx: ink left minus the character's left edge
struct GlyphStyle { const char* chars; const Glyph* g; int16_t dy; };   // g[i] draws chars[i]; dy: ink top minus the text's centre line

struct ShuttleAssets {
    Sprite dial[5];                        // ready, count-in, run, result, history
    uint8_t regX, regY; Sprite reg[9];     // shuttle register, 7 + index ticks
    uint8_t nameX, nameY; Sprite name[3];  // SHUTTLE, 1 MISS, HOLD TO STOP
    uint8_t digitX, digitY; Sprite digit[5];   // 1..5
    GlyphStyle big, metres, vo2;           // result
    GlyphStyle histDate, histLs, histVo2;  // history rows: Tamzen 7x14, grey date, black L-S and HR, red VO2max; dx from the left edge
    HandImage sweep, sweepHub, levelHand, shuttleHand;   // hands are exported pointing at 12
};

extern const ShuttleAssets kAssets;

#endif // SHUTTLE_ASSETS_HPP
