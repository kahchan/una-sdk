#ifndef DIAL_PAINTER_HPP
#define DIAL_PAINTER_HPP

#include "lvgl.h"

enum DialScreen : uint8_t { DIAL_READY, DIAL_COUNTIN, DIAL_RUN, DIAL_RESULT, DIAL_HISTORY };

struct DialView {
    uint8_t screen = DIAL_READY;
    uint8_t shuttles = 7;     // run: shuttles in this level, 7-15
    uint8_t warning = 0;      // run: 1 MISS
    uint8_t hint = 0;         // run: HOLD TO STOP, in place of the name
    uint8_t count = 1;        // count-in: 1-5
    char score[8] = "";       // result: "L-S", metres, VO2max, peak HR
    char metres[8] = "";
    char vo2[8] = "";
    char hr[8] = "";
    uint8_t rows = 0;         // history: rows to paint, each date / level-shuttle / VO2max / HR
    char hist[10][4][8] = {};
};

// One painter; its state is file-static.
lv_obj_t* dialPainterCreate(lv_obj_t* parent);
void dialPainterSet(const DialView& v);

#endif // DIAL_PAINTER_HPP
