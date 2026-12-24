#ifndef GLYPHS_HPP
#define GLYPHS_HPP

#include <cstdint>

struct Glyph { uint32_t at; uint8_t w, h; int8_t dx, dy; uint8_t adv; };   // alpha from pixel `at`; dx, dy: ink left and top from the pen on the baseline
struct GlyphFont { const char *chars; const Glyph *glyphs; };              // glyphs[i] draws chars[i]

extern const uint8_t kGlyphAlpha[];   // 0..3, row by row, four pixels to a byte from the low bits up
extern const GlyphFont kHard1, kHard2, kHard3, kAlone1, kAlone2, kAlone3, kWorded1, kWorded2, kWorded3;   // times: M:SS, MM:SS, H:MM:SS
extern const GlyphFont kNumeral;
extern const GlyphFont kHits;         // digits, and the whole words BURSTS 'B', BURST 'b', OF 'o' and HIT 'h'

enum Word : uint8_t { WORD_HARD, WORD_PAUSED, WORD_MINUTES,
    WORD_WARM_UP, WORD_EASY, WORD_TWO_BUZZES, WORD_GO, WORD_ONE_BUZZ, WORD_COOL_DOWN };
extern const Glyph kWords[];

#endif // GLYPHS_HPP
