// Buttons, snapshots and one full-screen image. The session logic lives in the service; the dial is painted by Dial.cpp.
#include <algorithm>
#include <iterator>
#include <new>
#ifdef AMBUSH_SIM
#include <cstdio>
#include <cstdlib>
#endif

#include "lvgl.h"

#include "Commands.hpp"
#include "Session.hpp"

#include "gui/Dial.hpp"

#include "SDK/GUI/Button.hpp"
#include "SDK/Interfaces/ICustomMessageHandler.hpp"
#include "SDK/Interfaces/IGuiLifeCycleCallback.hpp"
#include "SDK/Kernel/KernelProviderGUI.hpp"
#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Port/LVGL/LvglPort.hpp"

namespace {

using S = Ambush::Session;
constexpr uint32_t kSettleMs = 1000;    // a press this soon after the start or the end was meant for the screen before
constexpr uint32_t kIdleMs = 30000, kDoneMs = 60000;   // no key for this long closes the app; a session stays open

constexpr uint32_t kHoldMs = 500;      // a longer press winds on; the kernel sends no click for it
constexpr float kTurn[] = {-3, 9, 24}; // degrees left to turn, last first: the dial runs a little past its place and settles

uint16_t sPixels[kDialSize * kDialSize];

class Gui : public SDK::Interface::IGuiLifeCycleCallback, public SDK::Interface::ICustomMessageHandler
{
public:
    Gui()
        : mKernel(SDK::KernelProviderGUI::GetInstance().getKernel())
        , mScreen(lv_obj_create(nullptr))
        , mImage(lv_image_create(mScreen))
    {
        lv_obj_set_style_bg_color(mScreen, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(mScreen, LV_OPA_COVER, 0);
        mDsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        mDsc.header.cf = LV_COLOR_FORMAT_RGB565;
        mDsc.header.w = kDialSize;
        mDsc.header.h = kDialSize;
        mDsc.header.stride = kDialSize * 2;
        mDsc.data_size = sizeof sPixels;
        mDsc.data = reinterpret_cast<const uint8_t *>(sPixels);
        paint();
        lv_image_set_src(mImage, &mDsc);
        lv_timer_create([](lv_timer_t *t) { static_cast<Gui *>(lv_timer_get_user_data(t))->tick(); }, 100, this);
        lv_obj_add_event_cb(mScreen, &Gui::keyCb, LV_EVENT_KEY, this);
        SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(this);
        SDK::LVGL::Port::GetInstance().setCustomMessageHandler(this);
#ifdef AMBUSH_SIM
        simInit();
#endif
    }

    lv_obj_t *screen() const { return mScreen; }

private:
    static void keyCb(lv_event_t *e)
    {
        static_cast<Gui *>(lv_event_get_user_data(e))->onKey(static_cast<uint8_t>(lv_event_get_key(e)));
    }

    // In a run a press of any button pauses at once. A press comes before its click, so the click that belongs to that
    // press (or to one that came as the screen changed) does nothing.
    void onKey(uint8_t code)
    {
        namespace B = SDK::GUI::Button;
        mTouched = lv_tick_get();
        switch (code) {
            case B::L1_PRESS:
            case B::L2_PRESS:
            case B::R1_PRESS:
            case B::R2_PRESS: {
                const bool settling = lv_tick_elaps(mChanged) < kSettleMs;
                mSpent = mView.state == S::RUNNING || (mView.state == S::DONE && settling);
                if (mView.state == S::RUNNING && !(code == B::R1_PRESS && settling)) {   // a double click on start is not a pause
                    SDK::send_msg<CustomMessage::Pause>(mKernel);
                }
                if (setting() && (code == B::L1_PRESS || code == B::L2_PRESS)) {
                    mWinding = code == B::L1_PRESS ? 1 : -1;
                    mWoundAt = mTouched;
                    wind(true);
                }
            } break;
            case B::L1:
            case B::L2:
            case B::R1:
            case B::R2:
                if (!mSpent) {
                    click(code);
                }
                break;
            case B::L1_RELEASE:
            case B::L2_RELEASE:
                mWinding = 0;
                break;
            default:
                break;
        }
    }

    bool setting() const { return mView.state == S::SETUP && !mView.intro; }

    // One step of the length, like the ratchet of a kitchen timer. Only a press goes round the end; a hold stops there.
    void wind(bool round)
    {
        const int to = mLength + mWinding;
        if (!round && (to < 0 || to >= Ambush::kLengthCount)) {
            mWinding = 0;
            return;
        }
        mLength = static_cast<uint8_t>((to + Ambush::kLengthCount) % Ambush::kLengthCount);
        mPlan = Ambush::Plan(Ambush::kLengths[mLength], 0);
        mTurns = std::size(kTurn);
        mTurnWay = mWinding;
        turn();
        SDK::send_msg<CustomMessage::Wind>(mKernel);
    }

    void turn()
    {
        mView.turn = mTurns ? -mTurnWay * kTurn[--mTurns] : 0;
        paint();
    }

    void click(uint8_t code)
    {
        namespace B = SDK::GUI::Button;
        if (mView.state != S::PAUSED && code == B::R2) {
            leave();
        } else if (mView.state == S::SETUP) {
            if (code == B::R1 && mView.intro) {
                mView.intro = false;
                mLearnt = true;
                SDK::send_msg<CustomMessage::Learnt>(mKernel);
                paint();
            } else if (code == B::R1) {
                if (auto m = SDK::make_msg<CustomMessage::Start>(mKernel)) {
                    m->minutes = Ambush::kLengths[mLength];
                    m.send();
                }
            }
        } else if (mView.state == S::PAUSED) {
            if (code == B::R1) {
                SDK::send_msg<CustomMessage::Resume>(mKernel);
            } else if (code == B::R2) {
                SDK::send_msg<CustomMessage::Finish>(mKernel);
            }
        } else if (mView.state == S::DONE && code == B::R1) {
            SDK::send_msg<CustomMessage::Reset>(mKernel);
        }
    }

    bool active() const { return mView.state == S::RUNNING || mView.state == S::PAUSED; }

    void tick()
    {
        if (!mTold) {
            mTold = SDK::send_msg<CustomMessage::Refresh>(mKernel);
        }
        if (mView.state == S::RUNNING) {
            const uint32_t sec = std::min((mElapsedMs + lv_tick_elaps(mReceived)) / 1000, mPlan.total());
            if (sec != mView.sec) {
                mView.sec = sec;
                paint();
            }
        }
        if (mWinding && lv_tick_elaps(mWoundAt) >= kHoldMs) {
            mWoundAt += 200;
            mTouched = lv_tick_get();
            wind(false);
        } else if (mView.turn != 0) {
            turn();
        }
        if (mLeaving || (!active() && lv_tick_elaps(mTouched) >= (mView.state == S::DONE || mView.intro ? kDoneMs : kIdleMs))) {
            leave();
        }
    }

    void leave()
    {
        SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(nullptr);
        SDK::LVGL::Port::GetInstance().setCustomMessageHandler(nullptr);
        mKernel.sys.exit();
    }

    // Off screen the session goes on: the service gives the cues. Without a session tick() closes the app (the port still
    // holds the suspend message here).
    void onSuspend() override { mLeaving = !active(); }

    void onResume() override
    {
        mLeaving = false;
        mTouched = lv_tick_get();
        mTold = false;
    }

    bool customMessageHandler(SDK::MessageBase *msg) override
    {
        if (msg->getType() == CustomMessage::SNAPSHOT) {
            const auto &s = *static_cast<CustomMessage::Snapshot *>(msg);
            const uint16_t *length = std::find(std::begin(Ambush::kLengths), std::end(Ambush::kLengths), s.minutes);
            if (length == std::end(Ambush::kLengths)) {
                return true;
            }
            const auto state = static_cast<S::State>(s.state);
            const bool fresh = !mSynced || state != mView.state;
            if (fresh) {
                mChanged = mTouched = lv_tick_get();
                mWinding = 0;
                mView.turn = 0;
                // In SETUP the length on screen is the user's; the service only gives the first one.
                if (!mSynced || state != S::SETUP) {
                    mLength = static_cast<uint8_t>(length - Ambush::kLengths);
                }
                mPlan = Ambush::Plan(Ambush::kLengths[mLength], s.seed);
                mSynced = true;
            }
            mElapsedMs = s.elapsedMs;
            mReceived = lv_tick_get();
            mView.state = state;
            mView.sec = s.elapsedMs / 1000;
            mView.judged = s.judged;
            mView.intro = s.fresh && !mLearnt && state == S::SETUP;
            std::copy(s.missed, s.missed + Ambush::Score::kBytes, mView.missed);
            paint();
        }
        return true;
    }

    void paint()
    {
        paintDial(mView, mPlan, sPixels);
        lv_obj_invalidate(mImage);
    }

#ifdef AMBUSH_SIM
    // AMBUSH_SIM_SHOW=state,minutes,elapsed_s,seed[,judged,missed_bits]: one screen (state 4: the first-open screen). AMBUSH_SIM_KEYS=R1@1000,L2@3000: click a button at each
    // time (press, click, release, as the kernel sends them). AMBUSH_SIM_QUIT_MS: exit after that time.
    void simInit()
    {
        if (std::getenv("AMBUSH_SIM_SHOW")) {
            oneShot(500, [](Gui *g) {
                unsigned v[6] = {0, 10, 0, 1, 0, 0};
                std::sscanf(std::getenv("AMBUSH_SIM_SHOW"), "%u,%u,%u,%u,%u,%u", &v[0], &v[1], &v[2], &v[3], &v[4], &v[5]);
                g->mPlan = Ambush::Plan(static_cast<uint16_t>(v[1]), v[3]);
                g->mView = {static_cast<S::State>(v[0] % 4), v[2], static_cast<uint8_t>(v[4]), {static_cast<uint8_t>(v[5])}, v[0] == 4};
                g->mElapsedMs = v[2] * 1000;
                g->mReceived = lv_tick_get();
                g->paint();
            });
        }
        if (const char *keys = std::getenv("AMBUSH_SIM_KEYS")) {
            char side, row;
            uint32_t ms;
            int used = 0;
            while (std::sscanf(keys, " %c%c@%u%n", &side, &row, &ms, &used) == 3) {
                static void (*const click[4])(Gui *, uint32_t) = {&Gui::simKey<0>, &Gui::simKey<1>, &Gui::simKey<2>, &Gui::simKey<3>};
                click[(side == 'R') * 2 + (row == '2')](this, ms);
                keys += used + (keys[used] == ',');
            }
        }
        if (const char *quit = std::getenv("AMBUSH_SIM_QUIT_MS")) {
            oneShot(static_cast<uint32_t>(std::atoi(quit)), [](Gui *g) { g->leave(); });
        }
    }

    template <int I> static void simKey(Gui *gui, uint32_t ms)
    {
        gui->oneShot(ms, [](Gui *g) { g->onKey("qwer"[I]); });
        gui->oneShot(ms + 100, [](Gui *g) { g->onKey("1234"[I]); });
        gui->oneShot(ms + 200, [](Gui *g) { g->onKey("asdf"[I]); });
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
#endif

    const SDK::Kernel &mKernel;
    lv_obj_t *mScreen;
    lv_obj_t *mImage;
    lv_image_dsc_t mDsc = {};
    Ambush::Plan mPlan;
    DialView mView;
    uint8_t mLength = Ambush::kDefaultLength;   // index in kLengths
    uint32_t mElapsedMs = 0, mReceived = 0;     // the last snapshot's time, and the GUI tick it came at
    uint32_t mChanged = 0;   // GUI tick of the last new state
    uint32_t mTouched = 0;   // GUI tick of the last key, new state or resume
    uint32_t mWoundAt = 0;   // GUI tick of the press that winds, then of each step of the hold
    int8_t mWinding = 0;     // L1 (1) or L2 (-1) is down
    int8_t mTurnWay = 0;     // the way of the last step
    uint8_t mTurns = 0;      // steps left in kTurn
    bool mLearnt = false;    // the first-open screen is done, whatever a late snapshot says
    bool mSynced = false;    // a snapshot has come
    bool mTold = true;       // the service got the last refresh request
    bool mLeaving = false;
    bool mSpent = false;     // the last press was meant for a run
};

alignas(Gui) uint8_t sGuiStorage[sizeof(Gui)];

} // namespace

extern "C" const lv_font_t *una_lvgl_default_font(void)
{
    return &lv_font_montserrat_14;
}

extern "C" void una_lvgl_app_init(void)
{
    Gui *gui = new (sGuiStorage) Gui();
    lv_screen_load(gui->screen());
}
