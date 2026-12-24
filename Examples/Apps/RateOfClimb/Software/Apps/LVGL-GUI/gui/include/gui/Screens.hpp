#ifndef SCREENS_HPP
#define SCREENS_HPP

#include "Log.hpp"
#include "gui/Canvas.hpp"

// Every screen of the app, painted from plain values. No LVGL and no SDK, so Tests/screens_test.cpp draws them all.

enum class Scene : uint8_t { FIRST, FINDING, NO_SENSOR, DIAL, HOLD, PEAK, REACHED, LAP, DAYS, DAY };

struct View {
    Scene scene = Scene::DIAL;

    // Dial
    bool     rising = false, lift = false;
    float    needle = 0;             // metres a minute
    uint32_t today = 0;              // metres
    uint32_t gain = 0;

    uint8_t  peak = 0;               // dial: the next one. Peak, reached: the one to show
    uint32_t climbed = 0;            // metres in this lap
    uint16_t lap = 1;

    // Days and one day; the newest comes first. selected: from the top
    const Roc::Log *log = nullptr;
    int32_t  now = 0;                // today
    int32_t  day = 0;
    uint8_t  selected = 0;
};

class Screens {
public:
    enum Key : uint8_t { UP = 1, DOWN = 2, OPEN = 4, BACK = 8 };

    // Both of kPixels bytes. The second one keeps the dial without its needle.
    Screens(uint8_t *pixels, uint8_t *dial) : canvas(pixels), mDial(dial) {}
    void paint(const View &v);

    Canvas canvas;

    static int daysIn(const Roc::Log &log, int32_t now);       // lines on the page with the days
    static float inScale(float rate);

private:
    void face(uint8_t rim, uint8_t inside);
    void plate(const char *title, uint8_t head);
    void keys(uint8_t on, uint8_t key, uint8_t edge);
    void hint(const char *word, float x, float y);
    void hill(int i, int base, float part);
    void flag(int i, int base, float tall);
    void sky(int i, int bottom);
    void sign(const char *head, uint8_t colour, const char *big, const char *const (&line)[3], float y);

    void dial(const View &v);
    void first();
    void hold();
    void peak(const View &v);
    void reached(const View &v);
    void days(const View &v);
    void day(const View &v);
    struct Line { char left[8], right[20]; bool amber; };
    void rows(const char *title, const Line *line, int count, int selected, int from, bool amber, const char *word, uint8_t on);

    uint8_t *mDial;
    bool     mHasDial = false;
};

#endif // SCREENS_HPP
