#ifndef GLYPHS_HPP
#define GLYPHS_HPP

#include <cstdint>

struct Glyph { uint32_t at; uint8_t w, h; int8_t dx, dy; uint16_t adv; };   // alpha from pixel `at`; dx, dy: ink left and top from the pen on the baseline; adv in 1/8 px
struct Font { const char *chars; const Glyph *glyphs; };                    // glyphs[i] draws chars[i]

extern const uint8_t kGlyphAlpha[];   // 0..3, row by row, four pixels to a byte from the low bits up
// Oswald: capitals, digits and " +',-.:?".
extern const Font kText15, kText17, kText19, kText20;                                                       // medium
extern const Font kBold15, kBold17, kBold18, kBold19, kBold20, kBold21, kBold22, kBold24, kBold26, kBold32, kBold40, kBold46;

#endif // GLYPHS_HPP
