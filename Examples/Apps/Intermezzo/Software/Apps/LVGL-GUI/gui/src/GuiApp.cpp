#include <algorithm>
#include <new>
#ifdef INTERMEZZO_SIM
#include <cstdlib>
#endif

#include "lvgl.h"

#include "Commands.hpp"
#include "Day.hpp"
#include "gui/DayPainter.hpp"

#include "SDK/GUI/Button.hpp"
#include "SDK/Interfaces/ICustomMessageHandler.hpp"
#include "SDK/Interfaces/IGuiLifeCycleCallback.hpp"
#include "SDK/Kernel/KernelProviderGUI.hpp"
#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Port/LVGL/LvglPort.hpp"

#define LOG_MODULE_PRX      "Gui"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "SDK/UnaLogger/Logger.h"

namespace {

constexpr uint32_t kNumbersMs = 4000, kKeepMs = 600;
// The screen is a guest: it closes by itself, with no help from the service, which keeps the day (and a break) going.
constexpr uint32_t kIdleMs = 30000, kPromptMs = 60000, kStallMs = 60000, kDoneMs = 5000, kLaterMs = 1000;

struct Screen : SDK::Interface::ICustomMessageHandler, SDK::Interface::IGuiLifeCycleCallback {
    const SDK::Kernel &kernel = SDK::KernelProviderGUI::GetInstance().getKernel();
    lv_obj_t   *root = nullptr;
    lv_timer_t *hide = nullptr, *keep = nullptr;
    uint32_t    touched = 0, limit = kIdleMs;   // closes when nothing happens for limit ms
    Page        page = Page::Day;
    uint8_t     filled = 0;
    bool        leaving = false;
    bool        numbers = false;
    int         row = -1;       // HOURS page row (0 DAYS, 1 FROM, 2 TO), -1 = closed
    intermezzo::Window snap, edit;   // the last snapshot's window, and the copy HOURS changes
#ifdef INTERMEZZO_SIM
    bool        injected = false, wasPrompt = false;
#endif

    static void stop(lv_timer_t *&t)
    {
        if (t) lv_timer_delete(t);
        t = nullptr;
    }

    // One-shot: LVGL deletes the timer itself after the callback, so the callback clears the pointer.
    lv_timer_t *after(uint32_t ms, lv_timer_cb_t cb)
    {
        lv_timer_t *t = lv_timer_create(cb, ms, this);
        lv_timer_set_repeat_count(t, 1);
        return t;
    }

    void show(bool on)
    {
        numbers = on;
        dayPainterShowNumbers(on);
    }

    void stopAll()
    {
        stop(hide);
        stop(keep);
    }

    void closeAfter(uint32_t ms)
    {
        touched = lv_tick_get();
        limit = ms;
    }

    // Runs from an LVGL timer, when the port has released every message.
    void watch()
    {
        if (leaving || lv_tick_elaps(touched) >= limit) leave();
    }

    void tell(SDK::MessageType::Type type)   // the bare make_msg(kernel, type) crashes when the pool is empty
    {
        if (auto m = SDK::make_msg<SDK::MessageID>(kernel)) {
            m->setType(type);
            m.send();
        }
    }

    void showHours() { dayPainterHours(row, edit); }

    void openHours(int r)
    {
        stop(hide);
        stop(keep);
        edit = snap;
        row = r;
        showHours();
    }

    void closeHours(bool toNumbers)
    {
        row = -1;
        showHours();
        show(toNumbers);
    }

    // L1 UP, L2 DOWN, R1 SELECT, R2 BACK. R1 on the last row saves.
    void hoursKey(uint32_t key)
    {
        using namespace SDK::GUI::Button;
        if (key == R2_PRESS) {
            closeHours(true);
            return;
        }
        const int d = key == L1_PRESS ? 1 : key == L2_PRESS ? -1 : 0;
        if (key == R1_PRESS && row == 2) {
            if (auto m = SDK::make_msg<CustomMessage::SetWindow>(kernel)) {
                m->from = edit.from;
                m->to = edit.to;
                m->everyDay = edit.everyDay;
                m.send();
            }
            closeHours(false);
            return;
        }
        if (key == R1_PRESS) {
            ++row;
        } else if (row == 0 && d) {
            edit.everyDay = !edit.everyDay;
        } else if (row == 1) {
            edit.from = std::clamp<int>(edit.from + d, 20, std::min(48, edit.to - 4));
        } else if (row == 2) {
            edit.to = std::clamp<int>(edit.to + d, std::max(48, edit.from + 4), 95);
        }
        showHours();
    }

    void onKey(uint32_t key)
    {
        using namespace SDK::GUI::Button;
        if (page == Page::Day) closeAfter(kIdleMs);
        if (row >= 0) {
            hoursKey(key);
            return;
        }
        switch (key) {
            case R1_PRESS:
                if (page != Page::Day) {
                    if (page == Page::Prompt) {
                        LOG_INFO("R1: go\n");
                        tell(CustomMessage::GO);
                    }
                    break;
                }
                if (numbers) {
                    stop(hide);
                    stop(keep);
                    show(false);
                    break;
                }
                show(true);
                hide = after(kNumbersMs, [](lv_timer_t *t) {
                    auto *self = static_cast<Screen *>(lv_timer_get_user_data(t));
                    self->hide = nullptr;
                    self->show(false);
                });
                keep = after(kKeepMs, [](lv_timer_t *t) {
                    auto *self = static_cast<Screen *>(lv_timer_get_user_data(t));
                    self->keep = nullptr;
                    stop(self->hide);
                });
                break;
            case R2_PRESS:
                if (page == Page::Prompt) {
                    LOG_INFO("R2: later\n");
                    tell(CustomMessage::LATER);
                    closeAfter(kLaterMs);   // the service must get the message before this process ends
                } else {
                    LOG_INFO("R2: back\n");
                    leave();   // UNA's BACK: only the screen closes; the service keeps the day, and counts on in a break
                }
                break;
            case R1_RELEASE:
                stop(keep);
                break;
            case L1_PRESS:
                if (numbers && page == Page::Day) {
                    tell(CustomMessage::SWAP_LOOK);
                    if (hide) lv_timer_reset(hide);
                }
                break;
            case L2_PRESS:
                if (numbers && page == Page::Day) openHours(0);
                break;
            default:
                break;
        }
    }

    // The service asks for a fresh GUI at every Due, so a GUI that leaves the screen has nothing to keep. The port still
    // holds the suspend message here, so watch() exits. Without ticks off screen, the GUI stays loaded until it is resumed.
    void onSuspend() override
    {
        leaving = true;
        SDK::LVGL::Port::GetInstance().setCustomMessageHandler(nullptr);   // so the port gives snapshots back, not queues them
    }

    void onResume() override
    {
        leaving = false;
        SDK::LVGL::Port::GetInstance().setCustomMessageHandler(this);
        page = Page::Day;   // the next snapshot opens the right page, with its full time
        closeAfter(kIdleMs);
        tell(CustomMessage::REFRESH);
    }

    void leave()
    {
        stopAll();
        SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(nullptr);
        SDK::LVGL::Port::GetInstance().setCustomMessageHandler(nullptr);
        kernel.sys.exit();
    }

    bool customMessageHandler(SDK::MessageBase *msg) override
    {
        if (msg->getType() == CustomMessage::SNAPSHOT) {
            const CustomMessage::Day &s = static_cast<CustomMessage::Snapshot *>(msg)->d;
            LOG_INFO("snapshot %02u:%02u sit=%u longest=%u breaks=%u prompts=%u taken=%u flags=%u filled=%u steps=%u look=%u\n",
                     s.sec / 3600, s.sec / 60 % 60, s.sitMin, s.longestMin, s.breaks, s.prompts, s.taken,
                     s.flags, s.filled, s.steps, s.look);
            dayPainterSet(s);
            snap = {s.winFrom, s.winTo, s.everyDay != 0};
            const Page was = page;
            page = dayPainterPage();
            if (row >= 0 && page != Page::Day) closeHours(false);
            if (page != was) {
                closeAfter(page == Page::Prompt ? kPromptMs : page == Page::Burst ? kStallMs : was == Page::Burst ? kDoneMs : kLaterMs);
            } else if (page == Page::Burst && s.filled != filled) {
                closeAfter(kStallMs);
            }
            filled = s.filled;
#ifdef INTERMEZZO_SIM
            const bool prompt = page == Page::Prompt;
            if (const char *k = std::getenv("INTERMEZZO_SIM_KEY"); k && prompt && !wasPrompt) {   // 1 = R1 (go), 2 = R2 (later), on every prompt
                onKey(*k == '2' ? SDK::GUI::Button::R2_PRESS : SDK::GUI::Button::R1_PRESS);
            }
            wasPrompt = prompt;
            if (!injected) {   // the dummy video driver has no keys
                injected = true;
                if (std::getenv("INTERMEZZO_SIM_NUMBERS") || std::getenv("INTERMEZZO_SIM_SWAP") || std::getenv("INTERMEZZO_SIM_HOURS")) {
                    onKey(SDK::GUI::Button::R1_PRESS);
                    onKey(SDK::GUI::Button::R1_RELEASE);
                }
                if (std::getenv("INTERMEZZO_SIM_SWAP")) onKey(SDK::GUI::Button::L1_PRESS);
                if (const char *r = std::getenv("INTERMEZZO_SIM_HOURS")) {
                    onKey(SDK::GUI::Button::L2_PRESS);
                    for (int i = std::atoi(r); i > 0; --i) onKey(SDK::GUI::Button::R1_PRESS);
                }
            }
#endif
        }
        return true;
    }
};

alignas(Screen) uint8_t sScreenStorage[sizeof(Screen)];

void onKeyEvent(lv_event_t *e)
{
    static_cast<Screen *>(lv_event_get_user_data(e))->onKey(lv_event_get_key(e));
}

} // namespace

extern "C" const lv_font_t *una_lvgl_default_font(void)
{
    return &lv_font_montserrat_14;
}

extern "C" void una_lvgl_app_init(void)
{
    Screen *screen = new (sScreenStorage) Screen();
    SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(screen);
    SDK::LVGL::Port::GetInstance().setCustomMessageHandler(screen);

    screen->root = lv_obj_create(nullptr);
    lv_obj_remove_flag(screen->root, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_style_bg_color(screen->root, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(screen->root, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(screen->root, 0, 0);
    lv_obj_set_style_pad_all(screen->root, 0, 0);
    dayPainterCreate(screen->root);
    lv_obj_add_event_cb(screen->root, onKeyEvent, LV_EVENT_KEY, screen);
    lv_screen_load(screen->root);
    screen->closeAfter(kIdleMs);
    lv_timer_create([](lv_timer_t *t) { static_cast<Screen *>(lv_timer_get_user_data(t))->watch(); }, 250, screen);
#ifdef INTERMEZZO_SIM
    // INTERMEZZO_SIM_R2=ms presses R2 once; INTERMEZZO_SIM_SUSPEND=ms takes the screen away, as another app does.
    if (const char *ms = std::getenv("INTERMEZZO_SIM_R2")) {
        screen->after(std::atoi(ms), [](lv_timer_t *t) { static_cast<Screen *>(lv_timer_get_user_data(t))->onKey(SDK::GUI::Button::R2_PRESS); });
    }
    if (const char *ms = std::getenv("INTERMEZZO_SIM_SUSPEND")) {
        screen->after(std::atoi(ms), [](lv_timer_t *t) { static_cast<Screen *>(lv_timer_get_user_data(t))->onSuspend(); });
    }
#endif
}
