#ifndef GLYPHS_HPP
#define GLYPHS_HPP

#include <cstdint>

struct Glyph { char c; uint16_t adv; uint8_t w, h; int8_t dx, dy; uint16_t off; };   // adv in 1/16 px;  bits: h rows of (w + 7) / 8 bytes, MSB first; dx, dy from the line box origin
struct GlyphFont { const Glyph* glyphs; uint8_t count; uint8_t height; const uint8_t* bits; };   // height = line box height

extern const GlyphFont kTimeFont;   // Barlow Condensed 500 20 px: 0-9 :
extern const GlyphFont kBigFont;    // Barlow Condensed 600 84 px: 0-9
extern const GlyphFont kBig76Font;  // Barlow Condensed 600 76 px: 0-9 (look H)
extern const GlyphFont kBig52Font;  // Barlow Condensed 600 52 px: 0-9 : (prompt and break screens)
extern const GlyphFont kTinyFont;   // Tiny5 10 px; '*' is the middle dot

#endif // GLYPHS_HPP
