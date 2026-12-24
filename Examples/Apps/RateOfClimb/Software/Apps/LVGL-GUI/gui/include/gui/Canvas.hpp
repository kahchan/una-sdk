#ifndef CANVAS_HPP
#define CANVAS_HPP

#include <cstdint>

#include "gui/Glyphs.hpp"

// A 240 x 240 picture in the 64 colours of the panel, with no LVGL, so that the tests can draw every screen too.

constexpr int kSize = 240, kPixels = kSize * kSize;
constexpr int kMid = 120;            // everything turns about the middle of this pixel
constexpr float kCentre = 120.5f;

// Two bits each of red, green and blue.
constexpr uint8_t rgb(int r, int g, int b) { return static_cast<uint8_t>(r << 4 | g << 2 | b); }

// A flat ink: one colour, or `quarters` quarters of a second one mixed in as single pixels.
struct Ink {
    uint8_t a, b, quarters;

    constexpr Ink(uint8_t colour) : a(colour), b(colour), quarters(0) {}
    constexpr Ink(uint8_t a, uint8_t b, int quarters) : a(a), b(b), quarters(static_cast<uint8_t>(quarters)) {}
    uint8_t at(int x, int y) const
    {
        static constexpr uint8_t kBayer[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
        return quarters * 4 > kBayer[(y & 3) * 4 + (x & 3)] ? b : a;
    }
};

struct Pt { float x, y; };
Pt onDial(float deg, float radius);   // clockwise from 12 o'clock

struct Label { const char *text; const Font &font; float x, y; };

class Canvas {
public:
    uint8_t *px;   // kPixels bytes, of the owner

    explicit Canvas(uint8_t *pixels) : px(pixels) {}

    void clear(uint8_t colour);
    // Rows y0 up to y1, columns x0 up to x1 (neither y1 nor x1 included), inside the circle of `radius`.
    void band(int y0, int y1, float radius, Ink ink, int x0 = 0, int x1 = kSize);
    void ring(float inner, float outer, Ink ink);        // inner < r <= outer

    // Shapes add up in one mask; ink() paints it with soft edges and clears it. hard: without them.
    void line(Pt a, Pt b, float width);                  // square ends
    void disc(Pt centre, float radius);
    void shape(const Pt *corner, int corners);           // convex, either way round
    void ink(uint8_t colour, bool hard = false, float hole = 0);   // nothing inside the radius `hole`

    // The middle of the ink of the text goes to x, y.
    void text(const char *s, const Font &font, float x, float y, uint8_t colour);
    static int width(const char *s, const Font &font);   // of the ink

private:
    struct Box { int x0 = kSize, y0 = kSize, x1 = -1, y1 = -1; };

    bool reach(float x0, float y0, float x1, float y1, Box &box);

    uint8_t mMask[kPixels] = {};   // 0..64
    Box     mDirty;
};

#endif // CANVAS_HPP
