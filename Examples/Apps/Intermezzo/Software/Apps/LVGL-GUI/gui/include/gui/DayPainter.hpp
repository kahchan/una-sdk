#ifndef DAY_PAINTER_HPP
#define DAY_PAINTER_HPP

#include "lvgl.h"

#include "Commands.hpp"
#include "Day.hpp"

// One painter; its state is file-static.
lv_obj_t* dayPainterCreate(lv_obj_t* parent);
void dayPainterSet(const CustomMessage::Day& snap);
void dayPainterShowNumbers(bool numbers);
void dayPainterHours(int row, const intermezzo::Window& edit);   // row -1 closes the HOURS page

// What the last snapshot asks for: the prompt while a Due is open and not snoozed, the break while it runs, else the day.
enum class Page { Day, Prompt, Burst };
Page dayPainterPage();

#endif // DAY_PAINTER_HPP
