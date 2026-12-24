// The real service against a scripted kernel: a virtual clock and lost messages.
// Build and run, from this folder (UNA_SDK is the SDK root):
// c++ -std=c++17 -Wall -Wextra -Wno-unused-parameter -I ../Software/Libs/Header -I $UNA_SDK/Libs/Header -I $UNA_SDK/Tests/Host/support service_test.cpp ../Software/Libs/Sources/Service.cpp $UNA_SDK/Libs/Source/SensorLayer/SensorConnection.cpp $UNA_SDK/Libs/Source/UnaLogger/Logger.cpp $UNA_SDK/Tests/Host/support/KernelTestDoubles.cpp -o /tmp/service_test && /tmp/service_test
#include <cstdio>
#include <cstring>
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
using S = Ambush::Session;
using V = SDK::Message::RequestVibroPlay;

static int sFailures = 0;
#define CHECK(x) ((x) ? void() : (void)(++sFailures, std::printf("FAIL line %d: %s\n", __LINE__, #x)))

constexpr uint32_t kHr = 42;                 // the sensor handle
constexpr uint32_t kOpen = 1000000;          // GUI_RUN; the clock does not start at 0
constexpr uint32_t kStart = kOpen + 1000;    // R1

struct Sent {
    uint32_t t;
    MT::Type type;
    uint32_t arg;    // vibro: effects * 256 + the first effect; buzzer: notes; backlight: timeout; snapshot: state
};
constexpr uint32_t kGo = 256 + V::ALERT_750MS_100, kEase = 3 * 256 + V::BUZZ_1_100, kCool = 256 + V::SOFT_BUMP_100,
                   kRing = 256 + V::ALERT_750MS_100, kWind = 256 + V::SHARP_TICK_1_100, kPause = 256 + V::SHARP_CLICK_100;

struct ScriptedComm : StubAppComm {
    struct In { uint32_t t; SDK::MessageBase *msg; };
    StubSystem *sys = nullptr;
    std::vector<In> in;
    std::vector<Sent> out;
    CM::Snapshot last;
    uint8_t maxHr = 0;                       // 0: the kernel does not answer the settings request
    int connectFails = 0;
    uint32_t noPoolFrom = 0, noPoolTo = 0;   // every allocation fails in this time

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
            case MT::REQUEST_VIBRO_PLAY: arg = static_cast<V *>(m)->notesCount * 256 + static_cast<V *>(m)->notes[0].effect; break;
            case MT::REQUEST_BACKLIGHT_SET: arg = static_cast<SDK::Message::RequestBacklightSet *>(m)->autoOffTimeoutMs; break;
            case CM::SNAPSHOT: {
                const auto *s = static_cast<CM::Snapshot *>(m);
                arg = s->state;
                last.state = s->state;
                last.minutes = s->minutes;
                last.seed = s->seed;
                last.elapsedMs = s->elapsedMs;
                last.judged = s->judged;
                last.fresh = s->fresh;
                std::memcpy(last.missed, s->missed, sizeof last.missed);
            } break;
            case MT::REQUEST_SYSTEM_SETTINGS: {
                auto *r = static_cast<SDK::Message::RequestSystemSettings *>(m);
                r->heartRateCount = maxHr ? 6 : 0;
                r->heartRateTh[5] = maxHr;
            } break;
            case MT::REQUEST_SENSOR_LAYER_GET_DEFAULT: static_cast<SDK::Message::Sensor::RequestDefault *>(m)->handle = kHr; break;
            case MT::REQUEST_SENSOR_LAYER_CONNECT:
                if (connectFails > 0) {
                    --connectFails;
                    m->setResult(SDK::MessageResult::TIMEOUT);
                }
                break;
            default: break;
        }
        out.push_back({sys->nowMs, m->getType(), arg});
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

    void gui(uint32_t t, MT::Type type)
    {
        auto *m = new (::operator new(sizeof(SDK::MessageID))) SDK::MessageID();
        m->setType(type);
        comm.in.push_back({t, m});
    }
    void start(uint32_t t, uint16_t minutes)
    {
        auto *m = new (::operator new(sizeof(CM::Start))) CM::Start();
        m->minutes = minutes;
        comm.in.push_back({t, m});
    }
    void hr(uint32_t t, float bpm, float trust)
    {
        using E = SDK::Message::Sensor::EventData;
        E *e = new (::operator new(sizeof(E) + sizeof(float))) E();
        e->handle = kHr;
        e->count = 1;
        e->stride = sizeof(SDK::Sensor::Data) + sizeof(float);
        const float v[2] = {bpm, trust};
        std::memcpy(static_cast<void *>(e->data[0].mValue), v, sizeof v);
        comm.in.push_back({t, e});
    }
    void open(uint16_t minutes)
    {
        comm.in.clear();
        comm.out.clear();
        comm.noPoolFrom = comm.noPoolTo = 0;
        comm.maxHr = 0;
        comm.connectFails = 0;
        sys.nowMs = kOpen;
        gui(kOpen, MT::COMMAND_APP_NOTIF_GUI_RUN);
        if (minutes) start(kStart, minutes);
    }
    void run()
    {
        Service s(kernel);
        s.run();
    }
    std::vector<Sent> only(MT::Type type) const
    {
        std::vector<Sent> r;
        for (const Sent &s : comm.out) if (s.type == type) r.push_back(s);
        return r;
    }
};

int main()
{
    static Bench b;

    // Every length, start to end: the cues are exactly the plan, on time, and each has a buzz, a beep and the light.
    for (uint16_t m : Ambush::kLengths) {
        b.open(m);
        b.gui(kStart + m * 60000u + 5000, MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        const Ambush::Plan p(m, b.comm.last.seed);
        const auto cues = b.only(MT::REQUEST_VIBRO_PLAY);
        CHECK(cues.size() == p.count * 2u + 4);
        CHECK(b.only(MT::REQUEST_BUZZER_PLAY).size() == cues.size());
        CHECK(b.only(MT::REQUEST_BACKLIGHT_SET).size() == cues.size() + 1);
        for (const Sent &l : b.only(MT::REQUEST_BACKLIGHT_SET)) CHECK(l.arg == 5000);
        for (uint32_t i = 0; i < p.count && cues.size() == p.count * 2u + 4; ++i) {
            CHECK(cues[2 * i].t == kStart + p.bursts[i].at * 1000u && cues[2 * i].arg == kGo);
            CHECK(cues[2 * i + 1].t == kStart + p.bursts[i].end() * 1000u && cues[2 * i + 1].arg == kEase);
        }
        CHECK(cues[cues.size() - 4].t == kStart + p.coolAt() * 1000 && cues[cues.size() - 4].arg == kCool);
        for (uint32_t i = 0; i < 3; ++i) {   // the bell
            const Sent &c = cues[cues.size() - 3 + i];
            CHECK(c.t == kStart + p.total() * 1000 + i * 1000 && c.arg == kRing);
        }
        CHECK(b.comm.last.state == S::DONE && b.comm.last.elapsedMs == p.total() * 1000);
    }

    // A pause stops the time, is answered by a click, reminds every 30 s, and a resume goes on from there.
    {
        b.open(10);
        b.gui(kStart + 60000, CM::PAUSE);
        b.gui(kStart + 60500, CM::PAUSE);      // the same again changes nothing
        b.gui(kStart + 160000, CM::RESUME);
        b.gui(kStart + 170000, MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.gui(kStart + 170000, MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        const auto cues = b.only(MT::REQUEST_VIBRO_PLAY);
        CHECK(cues.size() == 4);
        for (uint32_t i = 0; i < cues.size(); ++i) CHECK(cues[i].arg == kPause && cues[i].t == kStart + 60000 + 30000 * i);
        CHECK(b.comm.last.state == S::RUNNING && b.comm.last.elapsedMs == 60000);
    }

    // Paused inside a burst: the resume gives the go cue again.
    {
        b.open(10);
        b.gui(kStart + 1, MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        // The seed comes from the clock, so find a time inside a burst by running until the first go.
        b.open(10);
        for (uint32_t s = 180; s < 300; s += 5) {   // the first wait is at most 90 s
            b.gui(kStart + s * 1000, CM::PAUSE);
            b.gui(kStart + s * 1000, CM::RESUME);
        }
        b.gui(kStart + 300000, MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        const Ambush::Plan p(10, b.comm.last.seed);
        uint32_t want = 0, got = 0;
        for (uint32_t s = 180; s < 300; s += 5) want += p.phase(s) == Ambush::HARD;
        for (const Ambush::Burst &u : p.bursts) want += u.at && u.at <= 300;
        for (const Sent &c : b.only(MT::REQUEST_VIBRO_PLAY)) got += c.arg == kGo;
        CHECK(want > 1 && got == want);
    }

    // A forgotten pause ends after 10 minutes, with what was done.
    {
        b.open(10);
        b.gui(kStart + 60000, CM::PAUSE);
        b.gui(kStart + 60000 + 700000, MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        CHECK(b.comm.last.state == S::DONE && b.comm.last.elapsedMs == 60000);
        CHECK(b.only(CM::SNAPSHOT).back().t == kStart + 60000 + 600000);
    }

    // End from a pause, then a second session.
    {
        b.open(10);
        b.gui(kStart + 5000, CM::FINISH);      // ignored: not paused
        b.gui(kStart + 6000, CM::PAUSE);
        b.gui(kStart + 7000, CM::FINISH);
        b.gui(kStart + 8000, CM::RESET);
        b.start(kStart + 9000, 8);
        b.gui(kStart + 10000, CM::REFRESH);
        b.gui(kStart + 11000, MT::COMMAND_APP_STOP);
        b.run();
        std::vector<uint32_t> states;
        for (const Sent &s : b.only(CM::SNAPSHOT)) states.push_back(s.arg);
        CHECK((states == std::vector<uint32_t>{S::SETUP, S::RUNNING, S::RUNNING, S::PAUSED, S::DONE, S::SETUP, S::RUNNING, S::RUNNING}));
        CHECK(b.comm.last.minutes == 8 && b.comm.last.elapsedMs == 1000);
    }

    // The next launch offers the last length (8, from above); a bad file or length changes nothing.
    {
        b.open(0);
        b.gui(kStart, MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        CHECK(b.comm.last.state == S::SETUP && b.comm.last.minutes == 8);
        b.fs.files.clear();
        b.fs.seedFile("Data/length.bin", "\x7f");
        b.open(11);
        b.gui(kStart + 1, MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        CHECK(b.comm.last.state == S::SETUP && b.comm.last.minutes == 10);
    }

    // A press stops the bell. Winding clicks only before the start.
    {
        b.open(8);
        b.gui(kOpen + 200, CM::WIND);
        b.gui(kOpen + 400, CM::WIND);
        std::swap(b.comm.in[1], b.comm.in[3]);
        std::swap(b.comm.in[1], b.comm.in[2]);
        b.gui(kStart + 1000, CM::WIND);
        b.gui(kStart + 480500, CM::RESET);
        b.gui(kStart + 490000, MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        const auto cues = b.only(MT::REQUEST_VIBRO_PLAY);
        uint32_t clicks = 0, late = 0;
        for (const Sent &c : cues) clicks += c.arg == kWind, late += c.t > kStart + 480000;
        CHECK(clicks == 2 && late == 0 && cues.back().t == kStart + 480000 && cues.back().arg == kRing);
    }

    // The first-open screen comes until it is read, and never again.
    {
        b.fs.files.clear();
        for (int i = 0; i < 3; ++i) {
            b.open(0);
            if (i == 1) b.gui(kOpen + 500, CM::LEARNT);
            b.gui(kStart, MT::COMMAND_APP_NOTIF_GUI_STOP);
            b.run();
            CHECK(b.comm.last.fresh == (i < 2));
        }
    }

    // No message pool as the session starts: the snapshot is sent again.
    {
        b.open(10);
        b.comm.noPoolFrom = kStart;
        b.comm.noPoolTo = kStart + 2500;
        b.gui(kStart + 5000, MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        CHECK(b.comm.last.state == S::RUNNING && b.only(CM::SNAPSHOT).back().t == kStart + 3000);
    }

    // Heart rate: a maximum of 200 makes the target 170. All high is all hit, all low is all missed, no trust is no judgement;
    // a sensor that fails twice is tried again; without a maximum the sensor stays off.
    for (int i = 0; i < 4; ++i) {
        b.open(10);
        b.comm.maxHr = i < 3 ? 200 : 0;
        b.comm.connectFails = 2;
        for (uint32_t s = 1; s <= 600; ++s) b.hr(kStart + s * 1000 - 500, i == 0 ? 170 : 169, i == 2 ? 0 : 2);
        b.gui(kStart + 601000, MT::COMMAND_APP_NOTIF_GUI_STOP);
        b.run();
        const Ambush::Plan p(10, b.comm.last.seed);
        uint32_t n = 0, bits = 0;   // the bursts long enough to judge
        for (uint32_t k = 0; k < p.count; ++k) {
            if (p.bursts[k].secs >= Ambush::kScoredSecs) ++n, bits |= 1u << k;
        }
        CHECK(b.comm.last.state == S::DONE && b.comm.last.judged == (i < 2 ? n : 0));
        CHECK(b.comm.last.missed[0] == (i == 1 ? bits : 0));
        CHECK(b.only(MT::REQUEST_SENSOR_LAYER_CONNECT).size() == (i < 3 ? 3 : 0));
        const auto off = b.only(MT::REQUEST_SENSOR_LAYER_DISCONNECT);
        CHECK(i < 3 ? !off.empty() && off[0].t == kStart + 600000 : off.empty());
    }

    // The GUI never comes up.
    {
        b.open(0);
        b.comm.in.clear();
        b.gui(kOpen + 100000, MT::COMMAND_APP_STOP);
        b.run();
        CHECK(b.sys.nowMs == kOpen + 5000);
    }

    std::puts(sFailures ? "service_test: FAILED" : "service_test: ok");
    return sFailures != 0;
}
