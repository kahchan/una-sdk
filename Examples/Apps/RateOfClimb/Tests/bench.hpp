#pragma once
// The real service on a virtual clock, with the made-up body of world.hpp and files in memory. The service has its own
// thread, but only one of the two threads runs at a time, so every run of the test is the same.
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <memory>
#include <mutex>
#include <new>
#include <thread>

#include "KernelTestDoubles.hpp"
#include "world.hpp"

#include "Clock.hpp"
#include "Commands.hpp"
#include "Service.hpp"
#include "Store.hpp"

#include "SDK/Kernel/KernelProviderService.hpp"
#include "SDK/Messages/CommandMessages.hpp"

using namespace SDK::TestSupport;
using namespace Roc;
namespace MT = SDK::MessageType;
using Snap = CustomMessage::Snapshot;
using E = SDK::Message::Sensor::EventData;

static int sFailures = 0;
static const char *sCase = "";
#define CHECK(x) ((x) ? void() : (void)(++sFailures, std::printf("FAIL %s, line %d: %s\n", sCase, __LINE__, #x)))

struct Comm : StubAppComm {
    enum : uint32_t { PRESS = 41, STEPS = 42 };
    struct Sensor { bool on = false; float period = 0; uint32_t latency = 0, since = 0; std::vector<std::pair<uint32_t, uint32_t>> held; };

    StubSystem *sys = nullptr;
    std::deque<SDK::MessageBase *> in;
    std::mutex m;
    std::condition_variable cv;
    bool testRuns = true, ended = false;
    uint32_t left = 0;
    Sensor press, steps;
    Snap last;
    int snaps = 0, buzz = 0, gui = 0, wakes = 0;
    bool noSensor = false, noLatency = false;

    void swap(bool toTest)
    {
        std::unique_lock<std::mutex> l(m);
        testRuns = toTest;
        cv.notify_all();
        cv.wait(l, [&] { return testRuns != toTest || (!toTest && ended); });
    }
    // The sensor layer: samples wait until the first of them is as old as the latency.
    void sample(Sensor &s, uint32_t ms, uint32_t v) { if (s.on) { if (s.held.empty()) s.since = ms; s.held.push_back({ms, v}); } }
    void flush(Sensor &s, uint32_t handle, int fields)
    {
        if (s.held.empty() || (!noLatency && sys->nowMs - s.since < s.latency)) return;
        const size_t stride = sizeof(SDK::Sensor::Data) + (fields - 1) * 4;
        E *e = new (::operator new(sizeof(E) + stride * s.held.size())) E();
        e->handle = handle;
        e->count = uint32_t(s.held.size());
        e->stride = uint32_t(stride);
        char *at = reinterpret_cast<char *>(e->data);
        for (auto &h : s.held) {
            auto *d = reinterpret_cast<SDK::Sensor::Data *>(at);
            d->mTimeStamp = h.first;
            d->mTimeStampUs = 0;
            std::memcpy(static_cast<void *>(d->mValue), &h.second, 4);
            at += stride;
        }
        s.held.clear();
        in.push_back(e);
    }
    bool getMessage(SDK::MessageBase *&msg, uint32_t timeout) override
    {
        while (true) {
            if (!in.empty()) {
                msg = in.front();
                in.pop_front();
                ++wakes;
                return true;
            }
            if (!left) {
                swap(true);
                continue;
            }
            if (!timeout) { ++wakes; return false; }
            const uint32_t step = std::min(timeout, left);
            sys->nowMs += step;
            left -= step;
            timeout -= step;
        }
    }
    bool sendMessage(SDK::MessageBase *q, uint32_t) override
    {
        q->setResult(SDK::MessageResult::SUCCESS);
        switch (q->getType()) {
            case MT::REQUEST_VIBRO_PLAY: ++buzz; break;
            case MT::REQUEST_APP_RUN_GUI: ++gui; break;
            case MT::REQUEST_SENSOR_LAYER_GET_DEFAULT: {
                auto *r = static_cast<SDK::Message::Sensor::RequestDefault *>(q);
                r->handle = r->id == SDK::Sensor::Type::PRESSURE ? PRESS : STEPS;
                if (noSensor) q->setResult(SDK::MessageResult::FAIL);
            } break;
            case MT::REQUEST_SENSOR_LAYER_CONNECT: {
                auto *r = static_cast<SDK::Message::Sensor::RequestConnect *>(q);
                Sensor &s = r->handle == PRESS ? press : steps;
                s = Sensor();
                s.on = true; s.period = r->period; s.latency = r->latency;
            } break;
            case MT::REQUEST_SENSOR_LAYER_DISCONNECT: (static_cast<SDK::Message::Sensor::RequestDisconnect *>(q)->handle == PRESS ? press : steps) = Sensor(); break;
            case CustomMessage::SNAPSHOT: std::memcpy(reinterpret_cast<char *>(&last) + sizeof(SDK::MessageBase), reinterpret_cast<char *>(q) + sizeof(SDK::MessageBase), sizeof(Snap) - sizeof(SDK::MessageBase)); ++snaps; break;
            default: break;
        }
        return true;
    }
};

struct Bench {
    StubSystem sys;
    StubLogger log;
    StubAppMemory mem;
    Comm comm;
    InMemoryFileSystem fs;
    SDK::Kernel kernel{sys, log, mem, comm, fs};
    std::unique_ptr<Service> service;
    std::thread thread;
    World w;
    std::time_t base = 0;        // the time of day when the world's clock was 0
    double bootT = 0;            // the world's clock at the last boot

    explicit Bench(unsigned seed = 1, Air air = {}, int32_t day = dayOf(2026, 12, 21), int hour = 8) : w(seed, air)
    {
        comm.sys = &sys;
        base = std::time_t(day) * 86400 + hour * 3600;
        SDK::KernelProviderService::CreateInstance(&kernel);
        w.onPressure = [this](uint32_t ms, float pa) { uint32_t v; std::memcpy(&v, &pa, 4); comm.sample(comm.press, ms, v); };
        w.onSteps = [this](uint32_t ms, uint32_t n) { comm.sample(comm.steps, ms, n); };
        w.onSecond = [this](uint32_t) {
            wait(1000);
            comm.flush(comm.press, Comm::PRESS, 2);
            comm.flush(comm.steps, Comm::STEPS, 1);
            wait(0);
            w.period = comm.press.on ? comm.press.period / 1000 : 2;
        };
    }
    ~Bench() { if (thread.joinable()) close(); }

    void post(MT::Type type)
    {
        auto *m = new (::operator new(sizeof(SDK::MessageID))) SDK::MessageID();
        m->setType(type);
        comm.in.push_back(m);
    }
    void boot()
    {
        w.t0 = 4294000000u - w.ms() + w.t0;      // the clock of the kernel starts again
        sys.nowMs = w.ms();
        bootT = w.t;
        comm.in.clear();
        comm.ended = false;
        comm.press = comm.steps = {};
        service = std::make_unique<Service>(kernel);
        comm.testRuns = true;
        thread = std::thread([this] {
            { std::unique_lock<std::mutex> l(comm.m); comm.cv.wait(l, [&] { return !comm.testRuns; }); }
            service->run();
            std::unique_lock<std::mutex> l(comm.m);
            comm.ended = comm.testRuns = true;
            comm.cv.notify_all();
        });
        wait(0);
    }
    void gui(bool on) { post(on ? MT::COMMAND_APP_NOTIF_GUI_RUN : MT::COMMAND_APP_NOTIF_GUI_STOP); wait(0); }
    void close() { post(MT::COMMAND_APP_STOP); wait(0); CHECK(comm.ended); thread.join(); }
    // The watch dies without a word: what was not saved is gone.
    void crash() { const auto saved = fs.files; close(); fs.files = saved; }
    void wait(uint32_t ms)
    {
        if (comm.ended) return;
        simTime() = base + std::time_t(w.t) - (std::time(nullptr) - real());
        comm.left = ms;
        std::unique_lock<std::mutex> l(comm.m);
        comm.testRuns = false;
        comm.cv.notify_all();
        comm.cv.wait(l, [&] { return comm.testRuns; });
    }
    static std::time_t real() { static const std::time_t t = (utc(), std::time(nullptr)); return t; }
    void act(Act a, uint8_t value = 0, int32_t day = 0, uint16_t minute = 0)
    {
        auto *m = new (::operator new(sizeof(CustomMessage::Do))) CustomMessage::Do();
        m->act = a; m->value = value; m->day = day; m->minute = minute;
        comm.in.push_back(m);
        wait(0);
    }
    Log file() { Log l; load(kernel, kLogPath, l); return l; }
    double total() { return file().total / 10.; }
    bool has(int flag) const { return comm.last.flags & flag; }
};
