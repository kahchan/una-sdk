#ifndef ROUTE_HPP
#define ROUTE_HPP

#include <cstdint>

// The recorded track, and how it becomes one line of the rosette. No SDK includes.
namespace Five {

struct Pt { float x, y; };

constexpr uint16_t kEstimated = 0x8000;   // in TrackPt::t: this point was not measured, it is borrowed from the last run

// Half metres east and north of the course's start; seconds since the start of the run.
struct TrackPt {
    int16_t  x, y;
    uint16_t t;

    bool  est() const { return t & kEstimated; }
    float secs() const { return t & 0x7FFF; }
    Pt    at() const { return {x * .5f, y * .5f}; }
};

struct Track {
    static constexpr uint16_t kMax = 720;
    uint16_t n = 0;
    TrackPt  p[kMax];
};

float distance(Pt a, Pt b);

// One line of the rosette in 1/128 px from the centre of the dial, as it is drawn for the first Saturday of the year.
struct Line {
    static constexpr uint8_t kMax = 96;
    uint8_t  n = 0;
    uint8_t  est[kMax / 8] = {};     // a bit for each borrowed point
    int16_t  x[kMax] = {}, y[kMax] = {};

    bool estimated(int i) const { return est[i >> 3] >> (i & 7) & 1; }
    Pt   at(int i) const { return {x[i] / 128.f, y[i] / 128.f}; }
};

// Turn and size of a course in the rosette: set once, from its first run, so that all its weeks line up.
struct Fit { float c = 1, s = 0, scale = 0; };   // scale in px for a metre; 0: the track has no shape

constexpr float kRoseOut = 102, kRoseIn = 56;

// The track with bends under about 70 m smoothed away, evenly spaced. For the pattern only.
struct Calm {
    static constexpr int kMax = 400;
    int  n = 0;
    Pt   p[kMax];
    bool est[kMax];

    void set(const Track &track);
};

// The largest size at which the line stays between two circles when it starts on the outer one.
Fit  fitBetween(const Pt *p, int n, float outer, float inner);
Fit  fitCourse(const Calm &calm);
void lineFor(const Calm &calm, const Fit &fit, Line &out);

// The same line fitted between two other circles, for the engraved rim.
void refit(const Line &in, float outer, float inner, Line &out);

// A made-up course, for the first open and until there is a run.
void sampleTrack(Track &out);

} // namespace Five

#endif // ROUTE_HPP
