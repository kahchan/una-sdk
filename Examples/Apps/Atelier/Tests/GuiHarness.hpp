#ifndef ATELIER_GUI_HARNESS_HPP
#define ATELIER_GUI_HARNESS_HPP

// Runs an app's real LVGL GUI on the fake kernel, as EntryPoint/LVGL/main.cpp does on the watch:
// ten ticks a second while on screen, and none while suspended.

#include "FakeKernel.hpp"

#include "SDK/Kernel/KernelProviderGUI.hpp"
#include "SDK/Messages/CommandMessages.hpp"
#include "SDK/Port/LVGL/LvglPort.hpp"

#include <sys/wait.h>
#include <unistd.h>

extern "C" void una_lvgl_app_init(void);

struct Gui : FakeKernel {
    using Btn = SDK::Message::EventButton;

    Gui()
    {
        gWallStart = 1798113600;   // 2026-12-24 12:00 UTC
        gClock = &sys;
        sys.onExit = [] { SDK::LVGL::Port::GetInstance().stop(); };
        resume(0);
    }

    void resume(uint32_t ms)
    {
        at(ms, [this] {
            mOnScreen = true;
            tick(sys.nowMs + 100);
            return id(SDK::MessageType::COMMAND_APP_GUI_RESUME);
        });
    }
    void suspend(uint32_t ms)
    {
        at(ms, [this] { mOnScreen = false; return id(SDK::MessageType::COMMAND_APP_GUI_SUSPEND); });
    }
    void click(uint32_t ms, Btn::Id button)
    {
        at(ms, [this, button] {
            auto *m = make<Btn>();
            m->id = button;
            m->event = Btn::Event::CLICK;
            return m;
        });
    }

    void run(uint32_t untilMs)
    {
        at(untilMs, [this] { SDK::LVGL::Port::GetInstance().stop(); return id(SDK::MessageType::EVENT_GUI_TICK); });
        SDK::KernelProviderGUI::CreateInstance(&kernel);
        SDK::LVGL::Port::GetInstance().init();
        una_lvgl_app_init();
        SDK::LVGL::Port::GetInstance().run();
    }

private:
    SDK::MessageBase *id(SDK::MessageType::Type t)
    {
        if (t == SDK::MessageType::EVENT_GUI_TICK) return make<SDK::Message::EventGuiTick>();
        auto *m = make<SDK::MessageID>();
        m->setType(t);
        return m;
    }
    void tick(uint32_t ms)
    {
        at(ms, [this]() -> SDK::MessageBase * {
            if (!mOnScreen) return nullptr;
            tick(sys.nowMs + 100);
            return id(SDK::MessageType::EVENT_GUI_TICK);
        });
    }
    bool mOnScreen = false;
};

// The port and the kernel provider are process-wide singletons, so each test gets its own process.
inline bool runForked(const char *name, void (*test)())
{
    std::fflush(stdout);
    const pid_t pid = fork();
    if (pid == 0) {
        test();
        std::fflush(stdout);
        _exit(gFailures ? 1 : 0);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    const bool ok = WIFEXITED(status) && WEXITSTATUS(status) == 0;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", name);
    return ok;
}

#endif // ATELIER_GUI_HARNESS_HPP
