#ifndef GLYPHS_HPP
#define GLYPHS_HPP

#include <cstdint>

struct Glyph { uint32_t at; uint8_t w, h; int8_t dx, dy; uint16_t adv; };   // alpha from pixel `at`; dx, dy: ink left and top from the pen on the baseline; adv in 1/8 px
struct Font { const char *chars; const Glyph *glyphs; };                    // glyphs[i] draws chars[i]

extern const uint8_t kGlyphAlpha[];   // 0..3, row by row, four pixels to a byte from the low bits up
extern const Font kText17, kText22, kText25, kText28, kText32;              // all of ASCII
extern const Font kTime35, kTime38, kTime42, kTime54, kTime58;              // digits and the colon; 42 also " km"

#endif // GLYPHS_HPP
