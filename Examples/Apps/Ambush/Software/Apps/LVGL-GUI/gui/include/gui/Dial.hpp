#ifndef DIAL_HPP
#define DIAL_HPP

#include <cstdint>

#include "Score.hpp"
#include "Session.hpp"

constexpr int kDialSize = 240;

struct DialView {
    Ambush::Session::State state = Ambush::Session::SETUP;
    uint32_t               sec = 0;       // elapsed; in SETUP not used
    uint8_t                judged = 0;    // bursts judged by heart rate
    uint8_t                missed[Ambush::Score::kBytes] = {};
    bool                   intro = false; // the first-open screen, in place of SETUP
    float                  turn = 0;      // SETUP: degrees the dial still has to turn, as it is wound
};

// Paints the whole dial as RGB565, in the panel's 64 colours only. Pure: no LVGL and no clock, so the host tests can call it.
void paintDial(const DialView &view, const Ambush::Plan &plan, uint16_t *out);

#endif // DIAL_HPP
