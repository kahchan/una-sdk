#include "gui/DialPainter.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "gui/ShuttleAssets.hpp"

namespace {

struct State {
    lv_obj_t* obj;
    DialView  view;
    lv_color_t palette[64];
} s;

void buildPalette()
{
    // ABGR2222 code (b<<4)|(g<<2)|r, each level 0..3 -> 0,85,170,255
    static const uint8_t lvl[4] = { 0, 85, 170, 255 };
    for (int c = 0; c < 64; ++c) {
        s.palette[c] = lv_color_make(lvl[c & 3], lvl[(c >> 2) & 3], lvl[(c >> 4) & 3]);
    }
}

// Paints one sprite at (ox, oy), for the rows the clip meets.
void paintSprite(lv_layer_t* layer, const lv_area_t& clip, const Sprite& sp, int32_t ox, int32_t oy)
{
    lv_draw_fill_dsc_t dsc;
    lv_draw_fill_dsc_init(&dsc);

    uint32_t pos = 0;
    for (uint32_t i = 0; i < sp.n; ++i) {
        uint32_t len = sp.runs[2 * i + 1];
        const uint8_t code = sp.runs[2 * i];
        if (oy + static_cast<int32_t>((pos + len - 1) / sp.w) < clip.y1) {
            pos += len;
            continue;
        }
        if (oy + static_cast<int32_t>(pos / sp.w) > clip.y2) {
            break;
        }
        dsc.color = s.palette[code];
        while (len > 0) {
            const int32_t y = oy + static_cast<int32_t>(pos / sp.w);
            const int32_t x = ox + static_cast<int32_t>(pos % sp.w);
            const uint32_t n = std::min<uint32_t>(len, sp.w - (x - ox));
            pos += n;
            len -= n;
            const lv_area_t a = { std::max(x, clip.x1), y, std::min<int32_t>(x + n - 1, clip.x2), y };
            if (y >= clip.y1 && y <= clip.y2 && a.x1 <= a.x2) {
                lv_draw_fill(layer, &dsc, &a);
            }
        }
    }
}

// A string of glyphs centred on (cx, cy), as the browser lays it out.
void paintText(lv_layer_t* layer, const lv_area_t& clip, const GlyphStyle& st, const char* str, int32_t cx, int32_t cy, bool left = false)
{
    auto index = [&st](char c) { const char* f = std::strchr(st.chars, c); return f ? f - st.chars : -1; };
    float total = 0;
    for (const char* p = str; *p; ++p) {
        if (index(*p) >= 0) total += st.g[index(*p)].adv;
    }
    float pen = left ? cx : cx + 0.5f - total / 2;
    for (const char* p = str; *p; ++p) {
        if (index(*p) < 0) continue;
        const Glyph& g = st.g[index(*p)];
        paintSprite(layer, clip, g.s, static_cast<int32_t>(std::lround(pen + g.dx)), cy + st.dy);
        pen += g.adv;
    }
}

void drawCb(lv_event_t* e)
{
    lv_layer_t* layer = lv_event_get_layer(e);
    const lv_area_t clip = layer->_clip_area;
    const DialView& v = s.view;

    paintSprite(layer, clip, kAssets.dial[v.screen], 0, 0);
    if (v.screen == DIAL_RUN) {
        paintSprite(layer, clip, kAssets.reg[v.shuttles - 7], kAssets.regX, kAssets.regY);
        paintSprite(layer, clip, kAssets.name[v.hint ? 2 : v.warning], kAssets.nameX, kAssets.nameY);
    } else if (v.screen == DIAL_COUNTIN) {
        paintSprite(layer, clip, kAssets.digit[v.count - 1], kAssets.digitX, kAssets.digitY);
    } else if (v.screen == DIAL_RESULT) {
        // Centres of the canvas result screen.
        paintText(layer, clip, kAssets.big, v.score, 120, 88);
        paintText(layer, clip, kAssets.metres, v.metres, 60, 150);
        paintText(layer, clip, kAssets.vo2, v.vo2, 120, 150);
        paintText(layer, clip, kAssets.metres, v.hr, 180, 150);
    } else if (v.screen == DIAL_HISTORY) {
        if (v.rows == 0) {
            paintText(layer, clip, kAssets.histDate, "NO TESTS YET", 120, 118);
        }
        for (int i = 0; i < v.rows; ++i) {
            const int32_t y = 55 + i * 14;
            paintText(layer, clip, kAssets.histDate, v.hist[i][0], 42, y, true);
            paintText(layer, clip, kAssets.histLs, v.hist[i][1], 94, y, true);
            paintText(layer, clip, kAssets.histVo2, v.hist[i][2], 139, y, true);
            paintText(layer, clip, kAssets.histLs, v.hist[i][3], 177, y, true);
        }
    }
}

} // namespace

lv_obj_t* dialPainterCreate(lv_obj_t* parent)
{
    buildPalette();
    lv_obj_t* obj = s.obj = lv_obj_create(parent);
    lv_obj_remove_style_all(obj);
    lv_obj_set_size(obj, 240, 240);
    lv_obj_set_pos(obj, 0, 0);
    lv_obj_remove_flag(obj, static_cast<lv_obj_flag_t>(LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE));
    lv_obj_add_event_cb(obj, drawCb, LV_EVENT_DRAW_MAIN, nullptr);
    return obj;
}

void dialPainterSet(const DialView& v)
{
    if (std::memcmp(&v, &s.view, sizeof v) == 0) {
        return;
    }
    s.view = v;
    lv_obj_invalidate(s.obj);
}
