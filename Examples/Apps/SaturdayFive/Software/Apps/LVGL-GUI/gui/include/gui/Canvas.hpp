#ifndef CANVAS_HPP
#define CANVAS_HPP

#include <cstdint>

#include "Route.hpp"
#include "gui/Glyphs.hpp"

// A 240 x 240 picture in the 64 colours of the panel, with no LVGL, so that the tests can draw every screen too.

constexpr int kSize = 240, kPixels = kSize * kSize;
constexpr float kMid = 120, kTurn = 6.2831853f;

// Two bits each of red, green and blue.
constexpr uint8_t rgb(int r, int g, int b) { return static_cast<uint8_t>(r << 4 | g << 2 | b); }
constexpr uint8_t kWhite = rgb(3, 3, 3), kPale = rgb(2, 2, 2), kGrey = rgb(1, 1, 1), kBlack = 0;
constexpr uint8_t kBlue = rgb(0, 1, 2), kNavy = rgb(0, 0, 1), kSky = rgb(1, 2, 3), kRed = rgb(3, 0, 0);

Five::Pt onDial(float deg, float radius);   // clockwise from 12 o'clock

// Is a point of the dial between 12 o'clock and `deg`, clockwise? Cheap enough to ask for each pixel.
class Sector {
public:
    explicit Sector(float deg);
    bool has(float x, float y) const   // from the centre
    {
        if (mAll) {
            return true;
        }
        const bool right = x > 0, before = x * mY - y * mX > 0;
        return mWide ? right || before : right && before;
    }

private:
    float mX, mY;
    bool  mWide, mAll;
};

struct Box { int x0 = kSize, y0 = kSize, x1 = -1, y1 = -1; };

enum class Align : uint8_t { LEFT, CENTRE, RIGHT };

class Canvas {
public:
    uint8_t *const px;   // kPixels bytes, of the owner

    explicit Canvas(uint8_t *pixels) : px(pixels) {}

    void clear(uint8_t colour);
    void box(int x0, int y0, int x1, int y1, uint8_t colour);   // x1, y1 not included

    // Strokes add up in one mask, so that a line that crosses itself is blended once; ink() paints and clears it.
    void stroke(Five::Pt a, Five::Pt b, float width);
    void ink(uint8_t colour);
    // The same without soft edges. depth 0..3 goes from pale to dark, dithered; below 0 the stroke is a pale dotted one.
    void inkShade(float depth);

    void line(Five::Pt a, Five::Pt b, float width, uint8_t colour) { stroke(a, b, width); ink(colour); }
    void dot(Five::Pt p, float width, uint8_t colour) { line(p, p, width, colour); }
    void arc(float from, float to, float radius, float width, uint8_t colour);

    void text(const char *s, float x, float baseline, const Font &font, uint8_t colour, Align align = Align::CENTRE);

    // Moves the strokes into a sum of many lines (32 is one full line) and clears the mask.
    void addTo(uint8_t *density);

private:

    uint8_t mMask[kPixels] = {};   // 0..64
    Box     mDirty;                // the part of the mask in use
};

#endif // CANVAS_HPP
