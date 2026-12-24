#ifndef SCREENS_HPP
#define SCREENS_HPP

#include "Calendar.hpp"
#include "Route.hpp"
#include "gui/Canvas.hpp"
#include "gui/Rosette.hpp"

// Every screen of the app, painted from plain values. No LVGL and no SDK, so Tests/screens_test.cpp draws them all.

enum class Scene : uint8_t {
    INTRO, EMPTY, HOME, WEEK, KEPT, FINDING, NO_FIX, READY, RUN, SPLIT, STOP, ASK, SHORT, DONE, INK, CODE, NO_ID, ENTER_ID
};

struct Row { const char *name; uint16_t secs; };   // a rival to pick; 0 seconds: nobody

// What the screen shows. Each scene uses only some of it.
struct View {
    Scene    scene = Scene::EMPTY;
    uint32_t secs = 0;             // the big time
    const char *title = "";        // the course
    const char *note = "", *note2 = "";
    const char *act = "";          // what Open does at home, and when a run is done

    // Home, one week, inking
    int         week = 0;          // the selected one
    Five::Date  date = {};
    bool        canStep = false;   // Up and Down have somewhere to go
    bool        hasKept = false;   // there are runs that are not in the rosette
    float       play = 0;          // 0..1 through an animation
    const Five::Track *track = nullptr;

    // Finding GPS and running
    float km = 0, rivalKm = -1;    // rivalKm below 0: there is no rival
    int   gap = 0;                 // seconds ahead
    bool  lost = false;
    int   split = 0;               // the kilometre just run

    Row     rows[3] = {};
    uint8_t rowCount = 0, row = 0;
    bool    canGoOn = true;

    const char *id = "";
    uint8_t digit = 0;             // the place that Up and Down change
};

// The lines the pictures are made of; the owner keeps them alive.
struct Album {
    const Five::Line *week[53] = {};   // nullptr: not inked
    int               count = 52;
    const Five::Line *pencil = nullptr;
};

class Screens {
public:
    Canvas canvas;

    explicit Screens(uint8_t *pixels);
    // Forget the rosette and the rim: the album or the course has changed.
    void setAlbum(const Album &album);
    void setCourse(const Five::Line *line);    // for the rim; nullptr: the made-up course
    void paint(const View &v);

private:
    enum RimSize : uint8_t { WIDE, MIDDLE, THIN, RIMS };

    void rim(RimSize size, float deg, uint8_t inside, uint8_t outside);   // outside 0: pencil
    void mark(float deg);
    void key(float deg, const char *word, bool halo = false, uint8_t colour = kBlue);
    void slip(const char *line1, const char *line2);
    void plate(int x0, int y0, int x1, int y1);
    void rosette(int skip);
    void chosen(const View &v);
    void centre(const View &v, bool withAct);

    void intro(const View &v);
    void empty(const View &v);
    void home(const View &v);
    void week(const View &v);
    void ready(const View &v);
    void run(const View &v);
    void split(const View &v);
    void done(const View &v);
    void inking(const View &v);
    void code(const View &v);
    void enterId(const View &v);

    Rosette  mRose;
    Density  mWork;
    Plate    mRim[RIMS];
    bool     mHasRim[RIMS] = {};
    int      mSkip = -2;           // the week left out of mRose; -2: mRose is not built
    int      mDrawn = -1;          // lines in the first-open animation so far
    Album    mAlbum;
    const Five::Line *mCourse = nullptr;
    Five::Line mSample;
};

#endif // SCREENS_HPP
