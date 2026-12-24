#ifndef ROSETTE_HPP
#define ROSETTE_HPP

#include "gui/Canvas.hpp"

// The year of runs, and the rim engraved from one course.

// Lines of one 240 x 240 picture, summed. 32 is one full line.
class Density {
public:
    void clear();
    void add(Canvas &pen, const Five::Line &line, float deg);
    // White, pale grey or grey (0..2): the more lines cross, the darker, dithered between the last two.
    int  level(int k) const;
    bool any(int k) const { return mSum[k] > 12; }
    bool dark(int k) const { return level(k) > 1; }
    bool inked(int k) const { return level(k) > 0; }

private:
    uint8_t mSum[kPixels];
};

// One bit for each pixel.
class Plate {
public:
    bool has(int k) const { return mBits[k >> 3] >> (k & 7) & 1; }
    void take(const Density &from, bool (Density::*test)(int k) const);

private:
    uint8_t mBits[kPixels / 8] = {};
};

// Strokes part of a week's line, `from` and `to` in points of the line. Borrowed parts are dotted.
void strokeLine(Canvas &c, const Five::Line &line, float deg, float from, float to, float width, bool dotted);
Five::Pt pointOf(const Five::Line &line, float deg, float at);

class Rosette {
public:
    // Prepares the year. skip: a week to leave out, or -1. Slow; the pictures below use the result.
    void build(Canvas &pen, Density &work, const Five::Line *const *weeks, int count, const Five::Line *pencil, int skip);
    void paint(Canvas &c) const;
    void paintHushed(Canvas &c) const;                             // half of the pixels, while a route inks itself in
    void paintWave(Canvas &c, float startDeg, float wave) const;   // wave 0..1: once round from startDeg, the year comes back

private:
    template <typename Pixel> void each(Canvas &c, Pixel pixel) const;
    void frame(Canvas &c) const;

    Plate   mInk, mDark;   // where lines are, and where they are so close that they look darker
    Plate   mPencil;
    int     mCount = 52;
    uint64_t mDone = 0;    // a bit for each inked week
};

#endif // ROSETTE_HPP
