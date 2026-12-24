// The five screens (ready, count-in, run, result, history) painted from the exported canvas frames. All test logic lives in the service.
#include <algorithm>
#include <cstdio>
#include <new>
#ifdef SHUTTLE_SIM
#include <cstdlib>
#endif

#include "lvgl.h"

#include "Commands.hpp"
#include "Test.hpp"

#include "gui/DialPainter.hpp"
#include "gui/ShuttleAssets.hpp"

#include "SDK/GUI/Button.hpp"
#include "SDK/GUI/LVGL/Buttons.hpp"
#include "SDK/GUI/LVGL/Draw.hpp"
#include "SDK/Interfaces/ICustomMessageHandler.hpp"
#include "SDK/Interfaces/IGuiLifeCycleCallback.hpp"
#include "SDK/Kernel/KernelProviderGUI.hpp"
#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Port/LVGL/LvglPort.hpp"

namespace {

using Test = Shuttle::Test;
using Btn = SDK::LVGL::Buttons;
constexpr uint32_t kHoldMs = 1000;
constexpr uint32_t kHintMs = 2000;
constexpr uint32_t kIdleMs = 30000, kResultMs = 60000;   // no key for this long closes the app; a test stays open

// Hands turn about their pivot; z-order is the order here. Hands are exported pointing at 12.
struct HandSpec { const HandImage* img; int32_t cx, cy; };
const HandSpec kHands[] = {
    { &kAssets.levelHand, 120, 68 }, { &kAssets.shuttleHand, 120, 172 }, { &kAssets.sweep, 120, 120 }, { &kAssets.sweepHub, 120, 120 }
};
enum { LEVEL_HAND, SHUTTLE_HAND, SWEEP, HUB };

class Gui : public SDK::Interface::IGuiLifeCycleCallback, public SDK::Interface::ICustomMessageHandler
{
public:
    Gui()
        : mKernel(SDK::KernelProviderGUI::GetInstance().getKernel())
        , mScreen(lv_obj_create(nullptr))
        , mButtons(mScreen)
    {
        lv_obj_set_style_bg_color(mScreen, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(mScreen, LV_OPA_COVER, 0);
        lv_obj_move_background(dialPainterCreate(mScreen));   // the button arcs exist already and go on top
        for (int i = 0; i < 4; ++i) {
            const HandImage &h = *kHands[i].img;
            lv_image_dsc_t &d = mHandDsc[i];
            d.header.magic = LV_IMAGE_HEADER_MAGIC;
            d.header.cf = LV_COLOR_FORMAT_RGB565A8;
            d.header.w = h.w;
            d.header.h = h.h;
            d.header.stride = h.w * 2;
            d.data_size = h.w * h.h * 3;
            d.data = h.px;
            mHand[i] = lv_image_create(mScreen);
            lv_obj_remove_flag(mHand[i], LV_OBJ_FLAG_CLICKABLE);
            lv_image_set_src(mHand[i], &d);
            lv_obj_set_pos(mHand[i], kHands[i].cx - h.pivotX, kHands[i].cy - h.pivotY);
            lv_image_set_pivot(mHand[i], h.pivotX, h.pivotY);
            lv_image_set_antialias(mHand[i], false);
        }
        // The kernel ticks the GUI at 10 fps (SDK::GUI::Config::kFrameRate); this is the sweep's whole budget.
        lv_timer_create([](lv_timer_t *t) { static_cast<Gui *>(lv_timer_get_user_data(t))->tick(); }, 100, this);
        lv_obj_add_event_cb(mScreen, &Gui::keyCb, LV_EVENT_KEY, this);
        SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(this);
        SDK::LVGL::Port::GetInstance().setCustomMessageHandler(this);
        show(CustomMessage::Snapshot());   // a default snapshot is state 0, READY
#ifdef SHUTTLE_SIM
        simInit();
#endif
    }

    lv_obj_t *screen() const { return mScreen; }

private:
    static void keyCb(lv_event_t *e)
    {
        static_cast<Gui *>(lv_event_get_user_data(e))->onKey(static_cast<uint8_t>(lv_event_get_key(e)));
    }

    // Long press is not a button code (SDK/GUI/Button.hpp): R2 hold is timed here from R2_PRESS to R2_RELEASE.
    void onKey(uint8_t code)
    {
        namespace B = SDK::GUI::Button;
        mTouched = lv_tick_get();
        switch (code) {
            case B::L1:
                if (mState == Test::READY && !mHistoryOpen) {
                    SDK::send_msg<CustomMessage::HistoryReq>(mKernel);
                }
                break;
            case B::R1:
                if (mState == Test::READY && !mHistoryOpen) {
                    SDK::send_msg<CustomMessage::Start>(mKernel);
                }
                break;
            case B::L2:
                if (mState == Test::RUNNING) {
                    setHint(false);   // 1 MISS shows in its place
                    SDK::send_msg<CustomMessage::Miss>(mKernel);
                }
                break;
            case B::R2_PRESS:
                if (active() && !mHold) {
                    mHold = lv_timer_create(&Gui::holdCb, kHoldMs, this);
                    lv_timer_set_repeat_count(mHold, 1);
                    setHint(mState == Test::RUNNING);
                }
                break;
            case B::R2_RELEASE:
                if (mHold) {
                    cancelHold();
                    if (mState == Test::COUNTIN) {
                        SDK::send_msg<CustomMessage::Stop>(mKernel);
                    }
                }
                break;
            case B::R2:
                if (mHold) {
                    break;   // pressed in a test: the release decides, also when the test ends in between
                }
                if (mHistoryOpen) {
                    mHistoryOpen = false;
                    SDK::send_msg<CustomMessage::Refresh>(mKernel);
                } else if (mState == Test::DONE) {
                    SDK::send_msg<CustomMessage::Reset>(mKernel);
                } else if (!active()) {
                    leave();
                }
                break;
            default:
                break;
        }
    }

    static void holdCb(lv_timer_t *t)
    {
        Gui *self = static_cast<Gui *>(lv_timer_get_user_data(t));
        self->mHold = nullptr;
        SDK::send_msg<CustomMessage::Stop>(self->mKernel);
    }

    bool active() const { return mState == Test::COUNTIN || mState == Test::RUNNING; }

    void cancelHold()
    {
        if (mHold) {
            lv_timer_delete(mHold);
            mHold = nullptr;
        }
    }

    void setHint(bool on)
    {
        mView.hint = on;
        dialPainterSet(mView);
    }

    void tick()
    {
        if (!mTold) {
            tellFocus();
        }
        if (mView.hint && !mHold && lv_tick_elaps(mTouched) >= kHintMs) {
            setHint(false);
        }
        sweep();
        if (mLeaving || (!active() && lv_tick_elaps(mTouched) >= (mState == Test::DONE ? kResultMs : kIdleMs))) {
            leave();
        }
    }

    void leave()
    {
        SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(nullptr);
        SDK::LVGL::Port::GetInstance().setCustomMessageHandler(nullptr);
        mKernel.sys.exit();
    }

    // The kernel tells only the GUI. A full message pool leaves mTold false, and tick() tries again.
    void tellFocus()
    {
        mTold = mOnScreen ? SDK::send_msg<CustomMessage::Refresh>(mKernel) : SDK::send_msg<CustomMessage::Suspend>(mKernel);
    }

    // R2_RELEASE is dropped while suspended, so a pending hold would still fire on return.
    // Without a test there is nothing to keep, so tick() closes the app (the port still holds the suspend message here).
    void onSuspend() override
    {
        cancelHold();
        setHint(false);
        mOnScreen = false;
        mLeaving = !active();
        tellFocus();
    }

    void onResume() override
    {
        mTouched = lv_tick_get();
        mOnScreen = true;
        mLeaving = false;
        tellFocus();
    }

    bool customMessageHandler(SDK::MessageBase *msg) override
    {
        if (msg->getType() == CustomMessage::SNAPSHOT) {
            const auto &s = *static_cast<CustomMessage::Snapshot *>(msg);
            show(s);
#ifdef SHUTTLE_SIM
            simOnSnapshot(s);
#endif
        } else if (msg->getType() == CustomMessage::HISTORY) {
            const auto &h = *static_cast<CustomMessage::HistoryList *>(msg);
            mRowCount = std::min<uint8_t>(h.count, Shuttle::kHistoryMax);
            std::copy(h.results, h.results + mRowCount, mRows);
            mHistoryOpen = true;
            show(CustomMessage::Snapshot());   // state 0 = READY, so this paints the history
        }
        return true;
    }

    void show(const CustomMessage::Snapshot &s)
    {
        if (s.state != mState) {
            mTouched = lv_tick_get();
        }
        mState = s.state;
        mHistoryOpen = mHistoryOpen && s.state == Test::READY;
        DialView v;
        switch (s.state) {
            case Test::COUNTIN:
                v.screen = DIAL_COUNTIN;
                v.count = s.count;
                break;
            case Test::RUNNING:
                v.screen = DIAL_RUN;
                v.shuttles = s.shuttlesInLevel;
                v.warning = s.warning;
                v.hint = mView.hint;
                mStartAt = lv_tick_get() + s.startInMs;
                mEndAt = lv_tick_get() + s.endInMs;
                break;
            case Test::DONE:
                v.screen = DIAL_RESULT;
                std::snprintf(v.score, sizeof v.score, "%u-%u", s.scoreLevel, s.scoreShuttle);
                std::snprintf(v.metres, sizeof v.metres, "%u", s.distance);
                std::snprintf(v.vo2, sizeof v.vo2, "%u.%u", s.vo2Tenths / 10, s.vo2Tenths % 10);
                hrText(v.hr, s.peakHr);
                break;
            default:
                if (mHistoryOpen) {
                    historyView(v);
                }
                break;
        }
        mView = v;
        dialPainterSet(v);
        const bool hands = (s.state == Test::READY && !mHistoryOpen) || s.state == Test::RUNNING;
        for (lv_obj_t *h : mHand) {
            if (hands) {
                lv_obj_remove_flag(h, LV_OBJ_FLAG_HIDDEN);
            } else {
                lv_obj_add_flag(h, LV_OBJ_FLAG_HIDDEN);
            }
        }
        const bool run = s.state == Test::RUNNING;
        lv_image_set_rotation(mHand[LEVEL_HAND], run ? 3600 * s.level / 21 : 0);
        lv_image_set_rotation(mHand[SHUTTLE_HAND], run ? 3600 * s.shuttle / 15 : 0);
        sweep();
        // The other dials have their button marks in print.
        mButtons.set(Btn::NONE, run ? Btn::RED : Btn::NONE, Btn::NONE, active() ? Btn::RED : Btn::NONE);
    }

    static void hrText(char (&out)[8], uint8_t bpm)
    {
        std::snprintf(out, sizeof out, bpm ? "%u" : "--", bpm);
    }

    void historyView(DialView &v) const
    {
        static const char *const kMonth[12] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
        v.screen = DIAL_HISTORY;
        v.rows = mRowCount;
        for (uint8_t i = 0; i < mRowCount; ++i) {
            const Shuttle::Result &r = mRows[i];
            const int32_t vo2 = Shuttle::vo2maxTenths(r.level);
            std::snprintf(v.hist[i][0], sizeof v.hist[i][0], "%02u %s", r.day, kMonth[r.month - 1]);
            std::snprintf(v.hist[i][1], sizeof v.hist[i][1], "%u-%u", r.level, r.shuttle);
            std::snprintf(v.hist[i][2], sizeof v.hist[i][2], "%d.%d", static_cast<int>(vo2 / 10), static_cast<int>(vo2 % 10));
            hrText(v.hist[i][3], r.hr);
        }
    }

    // One turn of the sweep is one shuttle: the lane pacer.
    void sweep()
    {
        int32_t deg10 = 0;
        const int64_t dur = static_cast<int32_t>(mEndAt - mStartAt);
        if (mState == Test::RUNNING && dur > 0) {
            deg10 = static_cast<int32_t>(std::clamp<int64_t>(static_cast<int32_t>(lv_tick_get() - mStartAt), 0, dur) * 3600 / dur);
        }
        lv_image_set_rotation(mHand[SWEEP], deg10);
    }

#ifdef SHUTTLE_SIM
    // Simulator-only automation, driven by the same snapshots a runner's eyes would see.
    void simInit()
    {
        if (std::getenv("SHUTTLE_SIM_START")) {
            oneShot(1000, [](Gui *g) { g->onKey(SDK::GUI::Button::R1); });
        }
        if (const char *miss = std::getenv("SHUTTLE_SIM_MISS")) {
            std::sscanf(miss, "%u,%u", &mMiss[0], &mMiss[1]);
        }
        // SHUTTLE_SIM_SHOW=state,level,shuttle,warning,percent: show one frozen screen (count-in: shuttle = digit).
        if (const char *show = std::getenv("SHUTTLE_SIM_SHOW")) {
            std::sscanf(show, "%u,%u,%u,%u,%u", &mShow[0], &mShow[1], &mShow[2], &mShow[3], &mShow[4]);
            oneShot(500, [](Gui *g) { g->simShow(); });
        }
        // SHUTTLE_SIM_STOP_MS=<ms>: hold R2 from then for 1.2 s. SHUTTLE_SIM_DONE_R2=1: click R2 1.5 s after the result shows.
        if (const char *stop = std::getenv("SHUTTLE_SIM_STOP_MS")) {
            const uint32_t ms = static_cast<uint32_t>(std::atoi(stop));
            oneShot(ms, [](Gui *g) { g->onKey(SDK::GUI::Button::R2_PRESS); });
            oneShot(ms + 1200, [](Gui *g) { g->onKey(SDK::GUI::Button::R2_RELEASE); });
        }
        // SHUTTLE_SIM_R2=ms[,ms]: click R2. SHUTTLE_SIM_SUSPEND=off_ms[,on_ms]: take the screen away, then give it back.
        if (const char *r2 = std::getenv("SHUTTLE_SIM_R2")) {
            uint32_t ms[2] = {0, 0};
            const int n = std::sscanf(r2, "%u,%u", &ms[0], &ms[1]);
            for (int i = 0; i < n; ++i) {
                oneShot(ms[i], [](Gui *g) { g->onKey(SDK::GUI::Button::R2_PRESS); });
                oneShot(ms[i] + 100, [](Gui *g) { g->onKey(SDK::GUI::Button::R2); });
                oneShot(ms[i] + 200, [](Gui *g) { g->onKey(SDK::GUI::Button::R2_RELEASE); });
            }
        }
        if (const char *off = std::getenv("SHUTTLE_SIM_SUSPEND")) {
            uint32_t ms[2] = {0, 0};
            const int n = std::sscanf(off, "%u,%u", &ms[0], &ms[1]);
            oneShot(ms[0], [](Gui *g) { g->onSuspend(); });
            if (n > 1) {
                oneShot(ms[1], [](Gui *g) { g->onResume(); });
            }
        }
        // SHUTTLE_SIM_HISTORY=open_ms[,back_ms]: press L1, then R2.
        if (const char *hist = std::getenv("SHUTTLE_SIM_HISTORY")) {
            uint32_t ms[2] = {0, 0};
            const int n = std::sscanf(hist, "%u,%u", &ms[0], &ms[1]);
            oneShot(ms[0], [](Gui *g) { g->onKey(SDK::GUI::Button::L1); });
            if (n > 1) {
                oneShot(ms[1], [](Gui *g) { g->onKey(SDK::GUI::Button::R2); });
            }
        }
        if (const char *quit = std::getenv("SHUTTLE_SIM_QUIT_MS")) {
            oneShot(static_cast<uint32_t>(std::atoi(quit)), [](Gui *g) { g->mKernel.sys.exit(); });
        }
    }

    void simShow()
    {
        CustomMessage::Snapshot s;
        s.state = mShow[0];
        s.level = s.scoreLevel = mShow[1];
        s.shuttle = s.scoreShuttle = s.count = mShow[2];
        s.warning = mShow[3];
        s.shuttlesInLevel = Shuttle::kShuttlesPerLevel[mShow[1] - 1];
        s.distance = Shuttle::distanceMetres(mShow[1], mShow[2]);
        s.vo2Tenths = Shuttle::vo2maxTenths(mShow[1]);
        s.peakHr = 196;
        // A shuttle of 10^7 ms stands still at the given percent.
        s.startInMs = -static_cast<int32_t>(mShow[4]) * 100000;
        s.endInMs = static_cast<int32_t>(100 - mShow[4]) * 100000;
        show(s);
    }

    void simOnSnapshot(const CustomMessage::Snapshot &s)
    {
        if (s.state == Test::DONE && std::getenv("SHUTTLE_SIM_DONE_R2")) {
            oneShot(1500, [](Gui *g) { g->onKey(SDK::GUI::Button::R2); });
        }
        if (s.state != Test::RUNNING) {
            return;
        }
        const uint32_t k = Shuttle::distanceMetres(s.level, s.shuttle) / Shuttle::kShuttleMetres;   // this shuttle ends at beep k
        for (uint32_t &m : mMiss) {
            if (m == k) {
                m = 0;
                oneShot((s.endInMs > 0 ? static_cast<uint32_t>(s.endInMs) : 0) + 30, [](Gui *g) { g->onKey(SDK::GUI::Button::L2); });
            }
        }
    }

    void oneShot(uint32_t ms, void (*fn)(Gui *))
    {
        struct Ctx { Gui *g; void (*fn)(Gui *); };
        lv_timer_t *t = lv_timer_create([](lv_timer_t *t) {
            Ctx *c = static_cast<Ctx *>(lv_timer_get_user_data(t));
            c->fn(c->g);
            delete c;
        }, ms ? ms : 1, new Ctx{this, fn});
        lv_timer_set_repeat_count(t, 1);
    }

    uint32_t mMiss[2] = {0, 0};
    uint32_t mShow[5] = {0, 1, 1, 0, 0};
#endif

    const SDK::Kernel &mKernel;
    lv_obj_t *mScreen;
    Btn mButtons;
    lv_obj_t *mHand[4] = {};
    lv_image_dsc_t mHandDsc[4] = {};
    uint32_t mStartAt = 0;   // GUI tick of the current shuttle's start and end
    uint32_t mEndAt = 0;
    lv_timer_t *mHold = nullptr;
    uint8_t mState = Test::READY;
    bool mHistoryOpen = false;
    bool mOnScreen = true;
    bool mTold = true;       // the service knows mOnScreen
    bool mLeaving = false;
    uint32_t mTouched = 0;   // GUI tick of the last key, new state or resume
    DialView mView;
    uint8_t mRowCount = 0;
    Shuttle::Result mRows[Shuttle::kHistoryMax] = {};
};

alignas(Gui) uint8_t sGuiStorage[sizeof(Gui)];

} // namespace

extern "C" const lv_font_t *una_lvgl_default_font(void)
{
    return &lv_font_montserrat_14;
}

extern "C" void una_lvgl_app_init(void)
{
    SDK::LVGL::Draw::init();
    Gui *gui = new (sGuiStorage) Gui();
    lv_screen_load(gui->screen());
}
