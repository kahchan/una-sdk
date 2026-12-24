#include <ctime>
#include <new>

#include "lvgl.h"

#include "AtelierShared.hpp"
#include "Commands.hpp"

#include "gui/faces/FaceAssets.hpp"
#include "gui/screens/MainScreen.hpp"

#include "SDK/GUI/Button.hpp"
#include "SDK/GUI/LVGL/Buttons.hpp"
#include "SDK/GUI/LVGL/Draw.hpp"
#include "SDK/Interfaces/IGuiLifeCycleCallback.hpp"
#include "SDK/Kernel/KernelProviderGUI.hpp"
#include "SDK/Port/LVGL/LvglPort.hpp"

#define LOG_MODULE_PRX      "Picker"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "SDK/UnaLogger/Logger.h"

// Labels from assets/images/labels.cpp: 0 = "Rotate daily", then the faces in table order.
extern const HandImage* const kPickerLabels[];

namespace {

constexpr int kChoices = AtelierShared::kMaxFace + 1;
static_assert(kChoices == 9, "labels.cpp declares nine labels");
constexpr int32_t kLabelCentreY = 200;
constexpr uint32_t kIdleMs = 30000;   // a full-size face with a fixed 10:09 must not stay up and pass for the time

// The design's sample values, per face, as the Values channels (see kFaceSources).
constexpr uint16_t kSample[CustomMessage::FACE_COUNT][3] = {
    { 624, 0, 0 },     // Field: steps 6240/10000
    { 624, 0, 0 },     // Diver
    { 58, 0, 0 },      // Doctor: resting HR 58 bpm
    { 733, 700, 0 },   // Track: active 22/30, floors 7/10
    { 624, 733, 0 },   // Panda: steps, active
    { 624, 700, 733 }, // Tricompax: steps, floors, active
    { 720, 420, 0 },   // Driver: battery 72, steps in the last hour 420/1000
    { 340, 180, 0 },   // Pilot: altitude 340 m, climb 180 m
};

class Picker : public SDK::Interface::IGuiLifeCycleCallback
{
public:
    Picker()
        : mKernel(SDK::KernelProviderGUI::GetInstance().getKernel())
        , mButtons(mScreen.root())
    {
        // Created last, so the label is on top of the face and the bezel arcs.
        mLabel = lv_image_create(mScreen.root());
        lv_obj_remove_flag(mLabel, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(mScreen.root(), &Picker::keyCb, LV_EVENT_KEY, this);
        // L1/L2 scroll like the other menus, so only the select and back arcs light.
        mButtons.set(SDK::LVGL::Buttons::NONE, SDK::LVGL::Buttons::NONE,
                     SDK::LVGL::Buttons::AMBER, SDK::LVGL::Buttons::WHITE);

        const int32_t current = AtelierShared::readFace(mKernel.fs);
        mIndex = current < 0 ? 0 : current;
        mIdle = lv_timer_create([](lv_timer_t *t) { static_cast<Picker *>(lv_timer_get_user_data(t))->mKernel.sys.exit(); },
                                kIdleMs, this);
        SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(this);
#ifdef ATELIER_SIM_SAMPLES
        if (const char *start = std::getenv("ATELIER_PICKER_START")) {
            mIndex = std::atoi(start) % kChoices;
        }
        if (std::getenv("ATELIER_PICKER_CHOOSE")) {   // press R1 once, a moment after start
            lv_timer_t *t = lv_timer_create([](lv_timer_t *t) { static_cast<Picker *>(lv_timer_get_user_data(t))->onKey(SDK::GUI::Button::R1); },
                                            1500, this);
            lv_timer_set_repeat_count(t, 1);
        }
#endif
        show();
    }

    lv_obj_t *root() const { return mScreen.root(); }

private:
    // Time passes while suspended, so without this the picker would close as soon as it came back.
    void onResume() override { lv_timer_reset(mIdle); }

    static void keyCb(lv_event_t *e)
    {
        static_cast<Picker *>(lv_event_get_user_data(e))->onKey(static_cast<uint8_t>(lv_event_get_key(e)));
    }

    void onKey(uint8_t code)
    {
        namespace Btn = SDK::GUI::Button;
        lv_timer_reset(mIdle);
        switch (code) {
            case Btn::L1:
                mIndex = (mIndex + kChoices - 1) % kChoices;
                show();
                break;
            case Btn::L2:
                mIndex = (mIndex + 1) % kChoices;
                show();
                break;
            case Btn::R1:
                // Leave only once the file is in place; a failed write keeps the picker open.
                if (AtelierShared::writeFace(mKernel.fs, mIndex)) {
                    LOG_INFO("chose %d\n", mIndex);
                    mKernel.sys.exit();
                } else {
                    LOG_WARNING("could not save the choice\n");
                    mButtons.setR1(SDK::LVGL::Buttons::RED);   // R1 did not take
                }
                break;
            case Btn::R2:
                mKernel.sys.exit();
                break;
            default:
                break;
        }
    }

    void show()
    {
        // "Rotate daily" previews the face today's rotation would show.
        std::time_t now = std::time(nullptr);
        std::tm local {};
        localtime_r(&now, &local);
        const uint8_t face = mIndex == 0 ? AtelierShared::faceForDay(AtelierShared::localDay(local), CustomMessage::FACE_COUNT)
                                         : static_cast<uint8_t>(mIndex - 1);
        mScreen.onFace(face);
        mScreen.onTime(10, 9, 20);
        mScreen.onValues(kSample[face]);

        const HandImage &l = *kPickerLabels[mIndex];
        mLabelDsc.header.magic  = LV_IMAGE_HEADER_MAGIC;
        mLabelDsc.header.cf     = LV_COLOR_FORMAT_RGB565A8;
        mLabelDsc.header.w      = l.w;
        mLabelDsc.header.h      = l.h;
        mLabelDsc.header.stride = l.w * 2;
        mLabelDsc.data_size     = l.w * l.h * 3;
        mLabelDsc.data          = l.px;
        lv_image_set_src(mLabel, &mLabelDsc);
        lv_obj_set_pos(mLabel, 120 - l.pivotX, kLabelCentreY - l.pivotY);   // the label's pivot is its centre
    }

    const SDK::Kernel &mKernel;
    MainScreen         mScreen;
    SDK::LVGL::Buttons mButtons;
    lv_obj_t          *mLabel = nullptr;
    lv_timer_t        *mIdle = nullptr;
    lv_image_dsc_t     mLabelDsc {};
    int                mIndex = 0;
};

alignas(Picker) uint8_t sPickerStorage[sizeof(Picker)];

} // namespace

// LVGL's default font: the port's fallback needs one, and the picker draws no text.
extern "C" const lv_font_t *una_lvgl_default_font(void)
{
    return &lv_font_montserrat_14;
}

extern "C" void una_lvgl_app_init(void)
{
    SDK::LVGL::Draw::init();
    Picker *picker = new (sPickerStorage) Picker();
    lv_screen_load(picker->root());
}
