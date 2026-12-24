// The real service against a scripted kernel: a virtual clock, lost messages and a failing sensor.
// Build and run, from this folder (UNA_SDK is the SDK root):
// c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -I ../Software/Libs/Header -I $UNA_SDK/Libs/Header -I $UNA_SDK/Tests/Host/support service_test.cpp ../Software/Libs/Sources/Service.cpp $UNA_SDK/Libs/Source/SensorLayer/SensorConnection.cpp $UNA_SDK/Libs/Source/UnaLogger/Logger.cpp $UNA_SDK/Tests/Host/support/KernelTestDoubles.cpp -o /tmp/service_test && /tmp/service_test
#include <cstdio>
#include <cstring>
#include <functional>
#include <new>
#include <vector>

#include "KernelTestDoubles.hpp"

#include "Commands.hpp"
#include "Service.hpp"

#include "SDK/Kernel/KernelProviderService.hpp"
#include "SDK/Messages/SensorLayerMessages.hpp"

using namespace SDK::TestSupport;
namespace MT = SDK::MessageType;
namespace CM = CustomMessage;

static int sFailures = 0;
#define CHECK(x) ((x) ? void() : (void)(++sFailures, std::printf("FAIL line %d: %s\n", __LINE__, #x)))

constexpr uint32_t kOpen = 1000000;          // GUI_RUN; the clock does not start at 0
constexpr uint32_t kStart = kOpen + 1000;    // R1
constexpr uint32_t kT0 = kStart + Shuttle::kCountInMs;
uint32_t at(uint32_t k) { return kT0 + Shuttle::beepOf(k).ms; }

struct Sent {
    uint32_t t;
    MT::Type type;
    uint32_t arg;   // buzzer: notes; vibro: effect; backlight: timeout; snapshot: state
};

struct ScriptedComm : StubAppComm {
    struct In { uint32_t t; SDK::MessageBase *msg; };
    StubSystem *sys = nullptr;
    std::vector<In> in;
    std::vector<Sent> out;
    uint32_t noPoolFrom = 0, noPoolTo = 0;   // every allocation fails in this time
    int connectFails = 0;

    bool getMessage(SDK::MessageBase *&msg, uint32_t timeout) override
    {
        if (in.empty()) {
            std::printf("FAIL: the service did not stop\n");
            std::exit(1);
        }
        const uint32_t dt = in.front().t > sys->nowMs ? in.front().t - sys->nowMs : 0;
        if (dt > timeout) {
            sys->nowMs += timeout;
            return false;
        }
        sys->nowMs += dt;
        msg = in.front().msg;
        in.erase(in.begin());
        return true;
    }

    void *allocateMessage(size_t size) override
    {
        return sys->nowMs >= noPoolFrom && sys->nowMs < noPoolTo ? nullptr : StubAppComm::allocateMessage(size);
    }

    bool sendMessage(SDK::MessageBase *m, uint32_t) override
    {
        uint32_t arg = 0;
        m->setResult(SDK::MessageResult::SUCCESS);
        switch (m->getType()) {
            case MT::REQUEST_BUZZER_PLAY: arg = static_cast<SDK::Message::RequestBuzzerPlay *>(m)->notesCount; break;
            case MT::REQUEST_VIBRO_PLAY: arg = static_cast<SDK::Message::RequestVibroPlay *>(m)->notes[0].effect; break;
            case MT::REQUEST_BACKLIGHT_SET: arg = static_cast<SDK::Message::RequestBacklightSet *>(m)->autoOffTimeoutMs; break;
            case CM::SNAPSHOT: arg = static_cast<CM::Snapshot *>(m)->state; break;
            case MT::REQUEST_SENSOR_LAYER_GET_DEFAULT: static_cast<SDK::Message::Sensor::RequestDefault *>(m)->handle = 42; break;
            case MT::REQUEST_SENSOR_LAYER_CONNECT:
                if (connectFails > 0) {
                    --connectFails;
                    m->setResult(SDK::MessageResult::TIMEOUT);
                }
                break;
            default: break;
        }
        out.push_back({sys->nowMs, m->getType(), arg});
        if (m->getResult() == SDK::MessageResult::TIMEOUT) {
            sys->nowMs += 100;   // it blocked for its whole timeout
        }
        return true;
    }
};

// KernelProviderService keeps its first kernel, so every scenario shares this one.
struct Bench {
    StubSystem sys;
    StubLogger log;
    StubAppMemory mem;
    ScriptedComm comm;
    InMemoryFileSystem fs;
    SDK::Kernel kernel{sys, log, mem, comm, fs};

    Bench()
    {
        comm.sys = &sys;
        SDK::KernelProviderService::CreateInstance(&kernel);
    }

    template <typename T> T *add(uint32_t t, T *m) { comm.in.push_back({t, m}); return m; }
    void gui(uint32_t t, MT::Type type)
    {
        add(t, new (::operator new(sizeof(SDK::MessageID))) SDK::MessageID())->setType(type);
    }
    void hr(uint32_t t, float bpm, float trust)
    {
        using E = SDK::Message::Sensor::EventData;
        E *e = new (::operator new(sizeof(E) + sizeof(float))) E();
        e->handle = 42;
        e->count = 1;
        e->stride = sizeof(SDK::Sensor::Data) + sizeof(float);
        const float v[2] = {bpm, trust};
        std::memcpy(static_cast<void *>(e->data[0].mValue), v, sizeof v);
        add(t, e);
    }

    void open()
    {
        comm.in.clear();
        comm.out.clear();
        comm.noPoolFrom = comm.noPoolTo = 0;
        comm.connectFails = 0;
        fs.files.clear();
        sys.nowMs = kOpen;
        gui(kOpen, MT::COMMAND_APP_NOTIF_GUI_RUN);
        gui(kStart, CM::START);
    }

    void run()
    {
        Service s(kernel);
        s.run();
    }

    Shuttle::History saved() const
    {
        Shuttle::History h;
        const std::string f = fs.readFile("Data/history.bin");
        h.decode(reinterpret_cast<const uint8_t *>(f.data()), f.size());
        return h;
    }

    int count(MT::Type type, uint32_t from = 0, uint32_t to = 0xFFFFFFFFu) const
    {
        int n = 0;
        for (const Sent &s : comm.out) n += s.type == type && s.t >= from && s.t < to;
        return n;
    }
    const Sent *last(MT::Type type) const
    {
        const Sent *r = nullptr;
        for (const Sent &s : comm.out) if (s.type == type) r = &s;
        return r;
    }
    bool sent(MT::Type type, uint32_t t, uint32_t arg) const
    {
        for (const Sent &s : comm.out) if (s.type == type && s.t == t && s.arg == arg) return true;
        return false;
    }
};

bool is(const Shuttle::History &h, uint32_t k)
{
    return h.size() == 1 && h[0].level == Shuttle::beepOf(k).level && h[0].shuttle == Shuttle::beepOf(k).shuttle;
}

int main()
{
    static Bench b;
    constexpr uint32_t kLight = 5000;   // the released light's timeout; 0 = held

    // Suspend with no resume: the light goes at once, the test ends 30 s later with the score at the suspend.
    {
        b.open();
        const uint32_t off = at(3) + 1000;
        b.gui(off, CM::SUSPEND);
        b.gui(at(60), MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        CHECK(b.sent(MT::REQUEST_BACKLIGHT_SET, off, kLight));
        CHECK(b.last(MT::REQUEST_BUZZER_PLAY)->t == off + 30000);
        CHECK(b.last(CM::SNAPSHOT)->t == off + 30000 && b.last(CM::SNAPSHOT)->arg == Shuttle::Test::DONE);
        CHECK(b.count(MT::REQUEST_SENSOR_LAYER_DISCONNECT, 0, off + 30001) == 1);
        CHECK(is(b.saved(), 3));
    }

    // Back within 30 s: the light is held again and no beep is lost.
    {
        b.open();
        b.gui(at(3) + 1000, CM::SUSPEND);
        b.gui(at(3) + 30000, CM::REFRESH);
        b.gui(at(20) + 10, CM::STOP);
        b.gui(at(30), MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        CHECK(b.sent(MT::REQUEST_BACKLIGHT_SET, at(3) + 30000, 0));
        for (uint32_t k = 0; k <= 20; ++k) CHECK(b.count(MT::REQUEST_BUZZER_PLAY, at(k), at(k) + 1) == 1);
        CHECK(is(b.saved(), 20));
    }

    // Suspended in the count-in: no test, no result.
    {
        b.open();
        b.gui(kStart + 2000, CM::SUSPEND);
        b.gui(at(20), MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        CHECK(b.last(CM::SNAPSHOT)->arg == Shuttle::Test::READY);
        CHECK(b.count(MT::REQUEST_BUZZER_PLAY, kStart + 32001) == 0 && b.saved().size() == 0);
    }

    // The app is stopped, or its GUI goes, in a test: the result is saved, and the light and the sensor are released.
    for (const MT::Type stop : {MT::COMMAND_APP_STOP, MT::COMMAND_APP_NOTIF_GUI_STOP}) {
        b.open();
        b.gui(at(9) + 500, stop);
        b.run();
        CHECK(is(b.saved(), 9));
        CHECK(b.sent(MT::REQUEST_BACKLIGHT_SET, at(9) + 500, kLight));
        CHECK(b.count(MT::REQUEST_SENSOR_LAYER_DISCONNECT) >= 1);
    }
    {
        b.open();
        b.gui(at(5) + 500, CM::SUSPEND);
        b.gui(at(7) + 500, MT::COMMAND_APP_STOP);
        b.run();
        CHECK(is(b.saved(), 5));
    }
    {
        b.open();
        b.gui(kStart + 1500, MT::COMMAND_APP_STOP);
        b.run();
        CHECK(b.saved().size() == 0 && b.sent(MT::REQUEST_BACKLIGHT_SET, kStart + 1500, kLight));
    }

    // R2 in the count-in goes back to ready.
    {
        b.open();
        b.gui(kStart + 1500, CM::STOP);
        b.gui(at(3), MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        CHECK(b.sent(CM::SNAPSHOT, kStart + 1500, Shuttle::Test::READY));
        CHECK(b.count(MT::REQUEST_BUZZER_PLAY, kStart + 1500) == 0 && b.saved().size() == 0);
    }

    // L2: accepted near a beep, a different buzz far from one and for a line that is already marked.
    {
        using V = SDK::Message::RequestVibroPlay;
        b.open();
        b.gui(at(1) + 4000, CM::MISS);
        b.gui(at(2) + 500, CM::MISS);
        b.gui(at(2) + 900, CM::MISS);
        b.gui(at(5), MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        CHECK(b.sent(MT::REQUEST_VIBRO_PLAY, at(1) + 4000, V::BUZZ_1_100));
        CHECK(b.sent(MT::REQUEST_VIBRO_PLAY, at(2) + 500, V::SHARP_TICK_1_100));
        CHECK(b.sent(MT::REQUEST_VIBRO_PLAY, at(2) + 900, V::BUZZ_1_100));
    }

    // The peak counts trust 1 to 3 only.
    {
        b.open();
        b.hr(at(1) + 100, 150, 1);
        b.hr(at(1) + 200, 230, 0);
        b.hr(at(1) + 300, 181, 3);
        b.hr(at(1) + 400, 240, 4);
        b.gui(at(3) + 100, CM::STOP);
        b.gui(at(4), MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        CHECK(is(b.saved(), 3) && b.saved()[0].hr == 181);
    }

    // A failed sensor connect: tried again, at least 5 s apart, never so close to a beep that it delays one.
    {
        b.open();
        b.comm.connectFails = 4;
        b.gui(at(20) + 10, CM::STOP);
        b.gui(at(21), MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        CHECK(b.count(MT::REQUEST_SENSOR_LAYER_CONNECT) == 5);
        uint32_t prev = 0;
        for (const Sent &s : b.comm.out) {
            if (s.type != MT::REQUEST_SENSOR_LAYER_CONNECT) continue;
            CHECK(s.t - prev >= 5000);
            prev = s.t;
        }
        for (uint32_t k = 0; k <= 20; ++k) CHECK(b.count(MT::REQUEST_BUZZER_PLAY, at(k), at(k) + 1) == 1);
    }

    // The message pool is empty when the test ends: the light and the result screen follow within 1 s of its return.
    {
        b.open();
        const uint32_t end = at(6) + 100;
        b.comm.noPoolFrom = end;
        b.comm.noPoolTo = end + 3500;
        b.gui(end, CM::STOP);
        b.gui(end + 20000, MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        CHECK(b.count(MT::REQUEST_BACKLIGHT_SET, end, end + 4501) == 1 && b.last(MT::REQUEST_BACKLIGHT_SET)->arg == kLight);
        CHECK(b.count(CM::SNAPSHOT, end, end + 4501) == 1 && b.last(CM::SNAPSHOT)->arg == Shuttle::Test::DONE);
        CHECK(is(b.saved(), 6));
    }

    std::puts(sFailures ? "service_test FAILED" : "service_test ok");
    return sFailures != 0;
}
