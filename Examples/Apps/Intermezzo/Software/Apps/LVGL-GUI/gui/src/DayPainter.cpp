#include "gui/DayPainter.hpp"

#include "gui/Glyphs.hpp"

#include "Day.hpp"

#include <cstdio>
#include <cstring>

namespace {

constexpr int32_t kSize = 240;
constexpr int32_t kPitch = 13;
// Pin centres sit at 48.5 + 13 c. A 10 px box is centred there, so its edge is 44 + 13 c: .5 rounds up, as Chrome snaps the canvas.
constexpr int32_t kEdge = 44;

constexpr uint32_t kAmber = 0xFFAA00, kWhite = 0xFFFFFF, kGrey = 0xAAAAAA, kDim = 0x555555, kBlue = 0x0000AA;   // look G
constexpr uint32_t kCream = 0xFFFFAA, kBlack = 0x000000, kBrown = 0xAA5500, kOlive = 0xAAAA55;                     // look H
constexpr uint8_t kLookH = 1;
// Tiny5 is generated in a normal-height line box (12 px); these screens use a 10 px one, which sits the caps 1 px higher
constexpr int32_t kTinyDy = -1;

struct State {
    CustomMessage::Day snap;
    bool                    numbers;
    int8_t                  row = -1;   // HOURS page: selected row, -1 = closed
    intermezzo::Window      edit;
    lv_obj_t*               obj;
} s;

intermezzo::Window window() { return { s.snap.winFrom, s.snap.winTo, s.snap.everyDay != 0 }; }

void fill(lv_layer_t* layer, uint32_t hex, int32_t x1, int32_t y1, int32_t x2, int32_t y2)
{
    lv_draw_fill_dsc_t dsc;
    lv_draw_fill_dsc_init(&dsc);
    dsc.color = lv_color_hex(hex);
    const lv_area_t a = { x1, y1, x2, y2 };
    lv_draw_fill(layer, &dsc, &a);
}

// First column of row y inside a circle of squared radius r2 / 4 about the middle of an s px box, or -1.
// Hard edges: a pixel is in when its centre is, so nothing blends to an off-palette colour.
int32_t inset(int32_t y, int32_t r2, int32_t s)
{
    for (int32_t x = 0; x < s / 2; ++x) {
        if ((2 * x - s + 1) * (2 * x - s + 1) + (2 * y - s + 1) * (2 * y - s + 1) <= r2) {
            return x;
        }
    }
    return -1;
}

// A pin, or a pill when w > s: the caps are the pin's own rows.
void pill(lv_layer_t* layer, uint32_t hex, int32_t x, int32_t y, int32_t w, int32_t s = 10)
{
    for (int32_t r = 0; r < s; ++r) {
        const int32_t i = inset(r, s * s, s);
        fill(layer, hex, x + i, y + r, x + w - 1 - i, y + r);
    }
}

// inner2 = (s - 2)^2: 1 px ring, (s - 4)^2: 2 px ring.
void ring(lv_layer_t* layer, uint32_t hex, int32_t x, int32_t y, int32_t inner2, int32_t s = 10)
{
    for (int32_t r = 0; r < s; ++r) {
        const int32_t i = inset(r, s * s, s), j = inset(r, inner2, s);
        if (j < 0) {
            fill(layer, hex, x + i, y + r, x + s - 1 - i, y + r);
        } else {
            fill(layer, hex, x + i, y + r, x + j - 1, y + r);
            fill(layer, hex, x + s - j, y + r, x + s - 1 - i, y + r);
        }
    }
}

void pattern(lv_layer_t* layer, const lv_area_t& clip)
{
    const CustomMessage::Day& sn = s.snap;
    const bool h = sn.look == kLookH;
    const uint32_t nowMin = sn.sec / 60;
    const intermezzo::Window window = ::window();
    const bool inWindow = window.contains(sn.sec, sn.weekday);

    for (int32_t r = 0; r < 12; ++r) {
        const int32_t y = kEdge + r * kPitch;
        if (y + 9 < clip.y1 || y > clip.y2) {
            continue;
        }
        int32_t run = -1;   // first column of the moved cells being joined into one pill (G) or slot (H)
        auto flush = [&](int32_t end) {
            if (run >= 0 && h) {
                // 6 px wide, centred on the pin: the box edge is 2 px in (45.5 rounds up)
                fill(layer, kBlack, kEdge + 2 + run * kPitch, y, kEdge + 7 + end * kPitch, y + 9);
            } else if (run >= 0) {
                pill(layer, kAmber, kEdge + run * kPitch, y, (end - run) * kPitch + 10);
            }
            run = -1;
        };
        for (int32_t c = 0; c < 12; ++c) {
            const int32_t i = r * 12 + c, x = kEdge + c * kPitch;
            const uint32_t start = i * 600;   // seconds
            const int32_t state = (sn.log[i >> 2] >> ((i & 3) * 2)) & 3;
            if (start >= sn.sec) {
                flush(c - 1);
                if (!h) {
                    fill(layer, kDim, x + 4, y + 4, x + 5, y + 5);
                }
            } else if (state == 1) {
                run = run < 0 ? c : run;
            } else {
                flush(c - 1);
                const bool work = window.contains(start, sn.weekday);
                const bool sit = work && inWindow && start / 60 + 10 + sn.sitMin > nowMin;
                if (h && state == 2) {
                    fill(layer, kBrown, x + 2, y, x + 7, y + 9);
                    fill(layer, kCream, x + 3, y + 1, x + 6, y + 8);
                } else if (h) {
                    fill(layer, sit ? kBlack : work ? kBrown : kOlive, x + 4, y + 4, x + 5, y + 5);
                } else if (state == 2) {
                    ring(layer, kGrey, x, y, 36);
                } else {
                    ring(layer, sit ? kWhite : work ? kDim : kBlue, x, y, 64);
                }
            }
        }
        flush(11);
    }
}

const Glyph* find(const GlyphFont& f, char c)
{
    for (int32_t g = 0; g < f.count; ++g) {
        if (f.glyphs[g].c == c) {
            return &f.glyphs[g];
        }
    }
    return nullptr;
}

// Width in 1/16 px.
int32_t textWidth(const GlyphFont& f, const char* str)
{
    int32_t w = 0;
    for (; *str; ++str) {
        if (const Glyph* g = find(f, *str)) {
            w += g->adv;
        }
    }
    return w;
}

// Text is centred on the screen, starts at x = left, or ends at x = right, with its line box at y; the pen runs in 1/16 px and each glyph lands on the pixel below it.
void text(lv_layer_t* layer, const lv_area_t& clip, const GlyphFont& f, const char* str, int32_t y, uint32_t hex, int32_t right = 0, int32_t left = 0)
{
    int32_t pen = left ? left * 16 : right ? right * 16 - textWidth(f, str) : (kSize * 16 - textWidth(f, str)) / 2;
    for (; *str; ++str) {
        const Glyph* g = find(f, *str);
        if (!g) {
            continue;
        }
        const int32_t stride = (g->w + 7) / 8;
        for (int32_t row = 0; row < g->h; ++row) {
            const int32_t py = y + g->dy + row;
            if (py < clip.y1 || py > clip.y2) {
                continue;
            }
            const uint8_t* bits = f.bits + g->off + row * stride;
            for (int32_t col = 0; col < g->w; ++col) {
                int32_t end = col;
                while (end < g->w && (bits[end >> 3] >> (7 - (end & 7))) & 1) {
                    ++end;
                }
                if (end > col) {
                    fill(layer, hex, pen / 16 + g->dx + col, py, pen / 16 + g->dx + end - 1, py);
                    col = end;
                }
            }
        }
        pen += g->adv;
    }
}

void numbers(lv_layer_t* layer, const lv_area_t& clip)
{
    const CustomMessage::Day& sn = s.snap;
    const bool h = sn.look == kLookH;
    const intermezzo::Window window = ::window();
    const bool inWindow = window.contains(sn.sec, sn.weekday);
    // Outside the window the day summary shows once there is any work-hours data; before the window and on days off it reads zero.
    const bool summary = !inWindow && (sn.longestMin || sn.breaks);
    char buf[40];
    constexpr int32_t kGap = 4;
    const uint32_t key = h ? kBrown : kGrey;
    text(layer, clip, kTinyFont, "LOOK", 61 + kTinyDy, key, 0, 26);
    text(layer, clip, kTinyFont, "HOURS", 169 + kTinyDy, key, 0, 26);
    text(layer, clip, kTinyFont, "BACK", 169 + kTinyDy, key, 214);
    int32_t y = h ? 50 : 34;
    auto line = [&](const GlyphFont& f, const char* str, uint32_t hex) {
        text(layer, clip, f, str, y, hex);
        y += f.height + kGap;
    };

    std::snprintf(buf, sizeof buf, "%02u:%02u", static_cast<unsigned>(sn.sec / 3600), static_cast<unsigned>(sn.sec / 60 % 60));
    line(h ? kTinyFont : kTimeFont, buf, h ? kBrown : kGrey);

    std::snprintf(buf, sizeof buf, "%u", summary ? sn.longestMin : sn.sitMin);
    line(h ? kBig76Font : kBigFont, buf, h ? kBlack : !summary && sn.sitMin >= 30 ? kAmber : kWhite);

    line(kTinyFont, summary ? "LONGEST SIT AT WORK, MIN" : sn.flags & CustomMessage::F_NODATA ? "NO MOVEMENT DATA" : "MIN SITTING", h ? kBlack : kGrey);
    if (h) {
        fill(layer, kBrown, 60, y, 179, y);
        y += 1 + kGap;
    }

    if (summary) {
        std::snprintf(buf, sizeof buf, h ? "%u BREAKS" : "%u BREAKS * %u OF %u PROMPTS", sn.breaks, sn.taken, sn.prompts);
    } else {
        std::snprintf(buf, sizeof buf, "LONGEST %u", sn.longestMin);
    }
    line(kTinyFont, buf, h ? kBrown : kAmber);

    if (summary) {
        std::snprintf(buf, sizeof buf, h ? "%u OF %u PROMPTS" : "WORK HOURS DONE", sn.taken, sn.prompts);
    } else {
        std::snprintf(buf, sizeof buf, "%u BREAKS TODAY", sn.breaks);
    }
    line(kTinyFont, buf, h ? kBrown : kDim);

    std::snprintf(buf, sizeof buf, "%s %02u:%02u-%02u:%02u", window.everyDay ? "EVERY DAY" : "MON-FRI", window.from / 4, window.from % 4 * 15,
                  window.to / 4, window.to % 4 * 15);
    line(kTinyFont, buf, h ? kBrown : kDim);
}

// The HOURS settings page. Rows are 46 px apart; a value sits 12 px under its label.
void hours(lv_layer_t* layer, const lv_area_t& clip)
{
    const bool h = s.snap.look == kLookH;
    const uint32_t label = h ? kBrown : kDim, off = h ? kBrown : kGrey, on = h ? kBlack : kAmber, key = h ? kBrown : kGrey;
    char val[3][12];
    std::snprintf(val[0], sizeof val[0], "%s", s.edit.everyDay ? "EVERY DAY" : "MON~FRI");
    std::snprintf(val[1], sizeof val[1], "%02u:%02u", s.edit.from / 4, s.edit.from % 4 * 15);
    std::snprintf(val[2], sizeof val[2], "%02u:%02u", s.edit.to / 4, s.edit.to % 4 * 15);
    static const char* const names[] = { "DAYS", "FROM", "TO" };
    text(layer, clip, kTinyFont, "HOURS", 30 + kTinyDy, h ? kBlack : kWhite);
    fill(layer, h ? kBrown : kDim, 105, 43, 134, 43);
    for (int32_t i = 0; i < 3; ++i) {
        const int32_t top = 58 + i * 46;
        text(layer, clip, kTinyFont, names[i], top + kTinyDy, label);
        text(layer, clip, kTimeFont, val[i], top + 12, i == s.row ? on : off);
    }
    const int32_t y = 58 + s.row * 46 + 12;
    if (h) {
        fill(layer, kBlack, 68, y, 73, y + 9);
    } else {
        pill(layer, kAmber, 66, y, 10);
    }
    text(layer, clip, kTinyFont, "UP", 61 + kTinyDy, key, 0, 26);
    text(layer, clip, kTinyFont, "DOWN", 169 + kTinyDy, key, 0, 26);
    text(layer, clip, kTinyFont, s.row == 2 ? "SAVE" : "NEXT", 61 + kTinyDy, key, 214);
    text(layer, clip, kTinyFont, "BACK", 169 + kTinyDy, key, 214);
}

// One more row of 12 big pins, 16 px apart. G: 12 px rings and a pill; H: 10 x 16 boxes and one slot. The filled pins are a prefix.
void bigPins(lv_layer_t* layer, bool h, bool burst, int32_t filled)
{
    if (filled > 0) {
        if (h) {
            fill(layer, kBlack, 27, 116, 27 + (filled - 1) * 16 + 9, 131);
        } else {
            pill(layer, kAmber, 26, 118, (filled - 1) * 16 + 12, 12);
        }
    }
    for (int32_t i = filled; i < 12; ++i) {
        const bool now = burst && i == filled;
        if (h) {
            fill(layer, now ? kBlack : kBrown, 27 + i * 16, 116, 27 + i * 16 + 9, 131);
            fill(layer, kCream, 28 + i * 16, 117, 27 + i * 16 + 8, 130);
        } else {
            ring(layer, now ? kWhite : kDim, 26 + i * 16, 118, 100, 12);
        }
    }
}

// The prompt (burst = false) and the break screen. The break's time left is the pins still to fill.
void flow(lv_layer_t* layer, const lv_area_t& clip, bool burst)
{
    const CustomMessage::Day& sn = s.snap;
    const bool h = sn.look == kLookH;
    const uint32_t dim = h ? kBrown : kGrey;
    char buf[16];
    if (burst) {
        const uint32_t left = (intermezzo::Engine::Slots - sn.filled) * 10;
        std::snprintf(buf, sizeof buf, "%u:%02u", static_cast<unsigned>(left / 60), static_cast<unsigned>(left % 60));
        text(layer, clip, kBig52Font, buf, 40, h ? kBlack : kWhite);
        text(layer, clip, kTinyFont, "LEFT", 98 + kTinyDy, dim);
        std::snprintf(buf, sizeof buf, sn.steps ? "%u STEPS" : "MOVE ANY WAY", sn.steps);
        text(layer, clip, kTinyFont, buf, 150 + kTinyDy, dim);
        text(layer, clip, kTinyFont, "BACK", 169 + kTinyDy, dim, 214);
    } else {
        std::snprintf(buf, sizeof buf, "%u", sn.sitMin);
        text(layer, clip, kBig52Font, buf, 34, h ? kBlack : kAmber);
        text(layer, clip, kTinyFont, "MIN SAT", 92 + kTinyDy, dim);
        text(layer, clip, kTinyFont, "GO", 61 + kTinyDy, dim, 214);
        text(layer, clip, kTinyFont, "LATER", 169 + kTinyDy, dim, 214);
    }
    bigPins(layer, h, burst, burst ? sn.filled : 0);
}

void drawCb(lv_event_t* e)
{
    lv_layer_t* layer = lv_event_get_layer(e);
    const lv_area_t& clip = layer->_clip_area;
    fill(layer, s.snap.look == kLookH ? kCream : kBlack, clip.x1, clip.y1, clip.x2, clip.y2);
    if (const Page p = dayPainterPage(); p != Page::Day) {
        flow(layer, clip, p == Page::Burst);
    } else if (s.row >= 0) {
        hours(layer, clip);
    } else if (s.numbers) {
        numbers(layer, clip);
    } else {
        pattern(layer, clip);
    }
}

} // namespace

lv_obj_t* dayPainterCreate(lv_obj_t* parent)
{
    lv_obj_t* obj = s.obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, kSize, kSize);
    lv_obj_set_pos(obj, 0, 0);
    lv_obj_remove_flag(obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    lv_obj_add_event_cb(obj, drawCb, LV_EVENT_DRAW_MAIN, nullptr);
    return obj;
}

void dayPainterSet(const CustomMessage::Day& snap)
{
    if (std::memcmp(&s.snap, &snap, sizeof snap) != 0) {
        s.snap = snap;
        lv_obj_invalidate(s.obj);
    }
}

void dayPainterHours(int row, const intermezzo::Window& edit)
{
    s.row = row;
    s.edit = edit;
    lv_obj_invalidate(s.obj);
}

Page dayPainterPage()
{
    const uint8_t f = s.snap.flags;
    return f & CustomMessage::F_BURST ? Page::Burst : (f & CustomMessage::F_PROMPT) && !(f & CustomMessage::F_SNOOZED) ? Page::Prompt : Page::Day;
}

void dayPainterShowNumbers(bool numbers)
{
    if (numbers != s.numbers) {
        s.numbers = numbers;
        lv_obj_invalidate(s.obj);
    }
}
