// Buttons, snapshots and one full-screen image. The metres live in the service; Screens.cpp paints. Which page is on the
// screen is decided here.
#include <algorithm>
#include <cmath>
#include <new>

#include "lvgl.h"

#include "Commands.hpp"
#include "Store.hpp"

#include "gui/Screens.hpp"

#include "SDK/GUI/Button.hpp"
#include "SDK/Interfaces/ICustomMessageHandler.hpp"
#include "SDK/Interfaces/IGuiLifeCycleCallback.hpp"
#include "SDK/Kernel/KernelProviderGUI.hpp"
#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Port/LVGL/LvglPort.hpp"

using namespace Roc;

namespace {

constexpr uint32_t kSettleMs = 600;        // a press this soon after a poster came up was meant for the page before
constexpr uint32_t kIdleMs = 60000;        // no key for this long closes the app; the service counts on
constexpr uint32_t kClimbMs = 10 * 60000;  // ... in a climb

uint16_t sPixels[kPixels];
uint8_t sDial[kPixels];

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
        mDsc.header.w = kSize;
        mDsc.header.h = kSize;
        mDsc.header.stride = kSize * 2;
        mDsc.data_size = sizeof sPixels;
        mDsc.data = reinterpret_cast<const uint8_t *>(sPixels);
        lv_image_set_src(mImage, &mDsc);
        lv_timer_create([](lv_timer_t *t) { static_cast<Gui *>(lv_timer_get_user_data(t))->tick(); }, 100, this);
        lv_obj_add_event_cb(mScreen, &Gui::keyCb, LV_EVENT_KEY, this);
        SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(this);
        SDK::LVGL::Port::GetInstance().setCustomMessageHandler(this);
    }

    lv_obj_t *screen() const { return mScreen; }

private:
    using Snap = CustomMessage::Snapshot;
    enum class Page : uint8_t { HOME, PEAKS, DAYS, DAY };

    // --- buttons ---

    static void keyCb(lv_event_t *e)
    {
        static_cast<Gui *>(lv_event_get_user_data(e))->onKey(static_cast<uint8_t>(lv_event_get_key(e)));
    }

    void onKey(uint8_t code)
    {
        namespace B = SDK::GUI::Button;
        mTouched = lv_tick_get();
        switch (code) {
            case B::R1_PRESS: press(Screens::OPEN); break;
            case B::R2_PRESS: press(Screens::BACK); break;
            case B::L1_PRESS: press(Screens::UP); break;
            case B::L2_PRESS: press(Screens::DOWN); break;
            case B::R2_RELEASE:
                // Not before: the launcher must not get the rest of this press.
                mLeaving = mLeaving || mLeaveOnRelease;
                break;
            default:
                break;
        }
    }

    void press(Screens::Key key)
    {
        if (!mSynced) {
            mLeaveOnRelease = key == Screens::BACK;
            return;
        }
        const Scene now = scene();
        if ((now == Scene::REACHED || now == Scene::LAP) && lv_tick_elaps(mSceneAt) < kSettleMs) {
            return;
        }
        mDirty = true;
        const int step = key == Screens::UP ? 1 : key == Screens::DOWN ? -1 : 0;
        switch (now) {
            case Scene::FIRST:
            case Scene::REACHED:
            case Scene::LAP:
                if (key == Screens::OPEN) {
                    // The log here goes ahead of the file, so that a second press does not wait for it.
                    if (now == Scene::FIRST) {
                        send(Act::STARTED);
                        mLog.seen = true;
                    } else if (now == Scene::REACHED) {
                        send(Act::POSTER, ++mLog.shown);
                    } else {
                        send(Act::LAP);
                        mLog.nextLap();
                    }
                } else if (key == Screens::BACK) {
                    mLeaveOnRelease = true;
                }
                break;
            case Scene::PEAK:
                mPeak = static_cast<uint8_t>(std::clamp(mPeak + step, 0, kPeaks - 1));
                if (key == Screens::BACK) {
                    mPage = Page::HOME;
                }
                break;
            case Scene::DAYS:
                mDay = std::clamp(mDay - step, 0, Screens::daysIn(mLog, mSnap.today) - 1);
                if (key == Screens::OPEN) {
                    mPage = Page::DAY;
                    mShownDay = mSnap.today - mDay;
                    mRow = 0;
                } else if (key == Screens::BACK) {
                    mPage = Page::HOME;
                }
                break;
            case Scene::DAY: {
                const Day *d = mLog.find(mShownDay);
                const int count = d ? d->count : 0;
                mRow = std::clamp(mRow - step, 0, std::max(0, count - 1));
                if (key == Screens::OPEN && count) {
                    const uint8_t row = static_cast<uint8_t>(count - 1 - mRow);
                    const uint16_t minute = d->row[row].minute;
                    send(Act::TOGGLE, row, mShownDay, minute);
                    mLog.toggle(mShownDay, row, minute);
                } else if (key == Screens::BACK) {
                    mPage = Page::DAYS;
                }
            } break;
            default:
                if (key == Screens::BACK) {
                    mLeaveOnRelease = true;
                } else if (now == Scene::DIAL || now == Scene::HOLD) {
                    if (key == Screens::OPEN) {
                        mPage = Page::PEAKS;
                        mPeak = std::min<uint8_t>(mLog.reached, kPeaks - 1);
                    } else if (key == Screens::DOWN) {
                        mPage = Page::DAYS;
                        mDay = 0;
                    }
                }
                break;
        }
    }

    // What is on the screen. A poster goes before every page.
    Scene scene() const
    {
        if (!mLog.seen) {
            return Scene::FIRST;
        }
        if (mLog.shown < mLog.reached) {
            return Scene::REACHED;
        }
        if (mLog.lapDone()) {
            return Scene::LAP;
        }
        switch (mPage) {
            case Page::PEAKS: return Scene::PEAK;
            case Page::DAYS:  return Scene::DAYS;
            case Page::DAY:   return Scene::DAY;
            default: break;
        }
        return mSnap.flags & Snap::NO_SENSOR ? Scene::NO_SENSOR : !(mSnap.flags & Snap::READY) ? Scene::FINDING : mSnap.flags & Snap::HOLD ? Scene::HOLD : Scene::DIAL;
    }

    // --- time ---

    void tick()
    {
        if (!mTold) {
            mTold = send(Act::REFRESH);
        }
        if (mSynced) {
            const Scene now = scene();
            if (now != mShown) {
                mShown = now;
                mSceneAt = lv_tick_get();
                mDirty = true;
            }
            if (now == Scene::DIAL) {
                const float way = Screens::inScale(mSnap.rate) - mNeedle;
                if (std::fabs(way) > .15f) {
                    mNeedle += std::fabs(way) < .6f ? way : way * .35f;
                    mDirty = true;
                }
            }
            if (mDirty) {
                paint();
            }
        }
        const bool climbing = mSynced && mShown == Scene::DIAL && mSnap.flags & Snap::RISING;
        if (mLeaving || lv_tick_elaps(mTouched) >= (climbing ? kClimbMs : kIdleMs)) {
            leave();
        }
    }

    void leave()
    {
        SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(nullptr);
        SDK::LVGL::Port::GetInstance().setCustomMessageHandler(nullptr);
        mKernel.sys.exit();
    }

    // Off screen there is nothing to draw, and closing lets the sensors slow down. tick() closes the app (the port still
    // holds the suspend message here).
    void onSuspend() override { mLeaving = true; }

    void onResume() override
    {
        mLeaving = false;
        mTouched = lv_tick_get();
        mTold = false;
    }

    // --- the service ---

    bool send(Act act, uint8_t value = 0, int32_t day = 0, uint16_t minute = 0)
    {
        auto m = SDK::make_msg<CustomMessage::Do>(mKernel);
        if (!m) {
            return false;
        }
        m->act = act;
        m->value = value;
        m->day = day;
        m->minute = minute;
        return m.send();
    }

    bool customMessageHandler(SDK::MessageBase *msg) override
    {
        if (msg->getType() != CustomMessage::SNAPSHOT) {
            return true;
        }
        const auto &s = *static_cast<Snap *>(msg);
        const bool newLog = !mSynced || s.files != mSnap.files;
        mSnap.files = s.files;
        mSnap.flags = s.flags;
        mSnap.today = s.today;
        mSnap.rate = s.rate;
        mSnap.gain = s.gain;
        mSnap.counted = s.counted;
        mSynced = true;
        if (newLog) {
            const uint8_t reached = mLog.reached;
            mLog = Log();
            load(mKernel, kLogPath, mLog);
            if (mLog.reached > reached) {
                mTouched = lv_tick_get();       // time to look at the poster
            }
        }
        mDirty = true;
        return true;
    }

    // --- the picture ---

    void paint()
    {
        mDirty = false;
        View v;
        const float gain = std::max(mSnap.gain, 0.f);
        const Day *today = mLog.find(mSnap.today);
        v.scene = mShown;
        v.rising = mSnap.flags & Snap::RISING;
        v.lift = mSnap.flags & Snap::LIFT;
        v.needle = mNeedle;
        v.today = today ? (today->dm + 5) / 10 : 0;
        v.gain = static_cast<uint32_t>(gain + .5f);
        uint32_t dm = mLog.climbed();
        v.lap = mLog.lap;
        v.log = &mLog;
        v.now = mSnap.today;
        v.day = mShownDay;
        switch (mShown) {
            case Scene::DIAL:
                v.peak = mLog.reached;
                if (v.rising && !v.lift) {      // the metres that the service will count in a moment
                    dm += static_cast<uint32_t>(std::max(gain - mSnap.counted, 0.f) * 10);
                }
                break;
            case Scene::PEAK:    v.peak = mPeak; break;
            case Scene::REACHED: v.peak = mLog.shown; break;
            case Scene::DAYS:    v.selected = static_cast<uint8_t>(mDay); break;
            case Scene::DAY:     v.selected = static_cast<uint8_t>(mRow); break;
            default: break;
        }
        v.climbed = (dm + 5) / 10;
        mScreens.paint(v);
        // The picture is in the second half of sPixels, so this never writes over a pixel that is still to be read.
        for (int k = 0; k < kPixels; ++k) {
            // Two bits a channel, spread over the 5, 6 and 5 bits.
            const uint16_t p = mScreens.canvas.px[k], r = p >> 4 & 3, g = p >> 2 & 3, b = p & 3;
            sPixels[k] = static_cast<uint16_t>((r << 3 | r << 1 | r >> 1) << 11 | (g << 4 | g << 2 | g) << 5 | (b << 3 | b << 1 | b >> 1));
        }
        lv_obj_invalidate(mImage);
    }

    const SDK::Kernel &mKernel;
    lv_obj_t *mScreen;
    lv_obj_t *mImage;
    lv_image_dsc_t mDsc = {};
    Screens  mScreens{reinterpret_cast<uint8_t *>(sPixels) + kPixels, sDial};
    Log      mLog;
    Snap     mSnap;

    Page     mPage = Page::HOME;
    Scene    mShown = Scene::FINDING;
    uint8_t  mPeak = 0;
    int      mDay = 0, mRow = 0;       // from the newest
    int32_t  mShownDay = 0;
    float    mNeedle = 0;
    uint32_t mSceneAt = 0, mTouched = 0;
    bool     mSynced = false;          // a snapshot has come
    bool     mTold = true;             // the service got the last refresh request
    bool     mDirty = true;
    bool     mLeaveOnRelease = false, mLeaving = false;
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
