#pragma once
// The real service with a scripted runner: a virtual clock, GPS fixes from a GPX file, files in memory. The service has its
// own thread, but only one of the two threads runs at a time, so every run of the test is the same.
#include <condition_variable>
#include <deque>
#include <mutex>
#include <new>
#include <thread>

#include "gpx.hpp"

#include "KernelTestDoubles.hpp"

#include "Clock.hpp"
#include "Commands.hpp"
#include "Service.hpp"

#include "SDK/Kernel/KernelProviderService.hpp"
#include "SDK/Messages/CommandMessages.hpp"

using namespace SDK::TestSupport;
using namespace Five;
namespace MT = SDK::MessageType;
using Snap = CustomMessage::Snapshot;
using E = SDK::Message::Sensor::EventData;

static int sFailures = 0;
static const char *sCase = "";
#define CHECK(x) ((x) ? void() : (void)(++sFailures, std::printf("FAIL %s, line %d: %s\n", sCase, __LINE__, #x)))

constexpr uint32_t kGps = 42, kT0 = 4294000000u;   // the kernel's clock wraps in the test

struct Comm : StubAppComm {
    StubSystem *sys = nullptr;
    std::deque<SDK::MessageBase *> in;
    std::mutex m;
    std::condition_variable cv;
    bool testRuns = true, ended = false;
    uint32_t left = 0;           // ms until the test runs again

    const Gpx *gpx = nullptr;    // nullptr: no fix
    double at = 0;               // seconds along it
    bool moving = false, connected = false;
    double noise = 0, stretch = 1;
    unsigned seed = 0;
    uint32_t toFix = 1000;

    Snap last;
    int buzz = 0, snaps = 0;
    bool noPool = false;

    void swap(bool toTest)
    {
        std::unique_lock<std::mutex> l(m);
        testRuns = toTest;
        cv.notify_all();
        cv.wait(l, [&] { return testRuns != toTest || (!toTest && ended); });
    }
    void pass(uint32_t ms)
    {
        sys->nowMs += ms;
        left -= ms;
        toFix -= ms;
        if (!toFix) {
            toFix = 1000;
            if (moving) at += 1;
            if (connected) {
                E *e = new (::operator new(sizeof(E) + 4 * sizeof(float))) E();
                e->handle = kGps;
                e->count = 1;
                e->stride = sizeof(SDK::Sensor::Data) + 4 * sizeof(float);
                const Geo g = gpx ? gpx->at(at, stretch, noise, seed) : Geo();
                const float v[] = {5, 0, g.lat, g.lon, 0};
                std::memcpy(static_cast<void *>(e->data[0].mValue), v, sizeof v);
                const uint32_t valid = gpx != nullptr;
                std::memcpy(reinterpret_cast<char *>(e->data[0].mValue) + 4, &valid, 4);
                in.push_back(e);
            }
        }
    }
    bool getMessage(SDK::MessageBase *&msg, uint32_t timeout) override
    {
        while (true) {
            if (!in.empty()) {
                msg = in.front();
                in.pop_front();
                return true;
            }
            if (!left) {
                swap(true);
                continue;
            }
            if (!timeout) return false;
            const uint32_t step = std::min({timeout, left, toFix});
            pass(step);
            timeout -= step;
        }
    }
    void *allocateMessage(size_t size) override { return noPool ? nullptr : StubAppComm::allocateMessage(size); }
    bool sendMessage(SDK::MessageBase *q, uint32_t) override
    {
        q->setResult(SDK::MessageResult::SUCCESS);
        switch (q->getType()) {
            case MT::REQUEST_VIBRO_PLAY: ++buzz; break;
            case MT::REQUEST_SENSOR_LAYER_GET_DEFAULT: static_cast<SDK::Message::Sensor::RequestDefault *>(q)->handle = kGps; break;
            case MT::REQUEST_SENSOR_LAYER_CONNECT: connected = true; break;
            case MT::REQUEST_SENSOR_LAYER_DISCONNECT: connected = false; break;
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

    Bench() { comm.sys = &sys; SDK::KernelProviderService::CreateInstance(&kernel); }

    void post(MT::Type type)
    {
        auto *m = new (::operator new(sizeof(SDK::MessageID))) SDK::MessageID();
        m->setType(type);
        comm.in.push_back(m);
    }
    void open(int32_t day, int64_t later = 0)   // later: seconds after 11:00
    {
        simTime() = std::time_t(day) * 86400 + 86400 - 3600 * 13 + later;   // 11:00 UTC; the test runs with TZ=UTC
        sys.nowMs = kT0;
        comm.in.clear();
        comm.connected = comm.ended = false;
        comm.buzz = 0;
        service = std::make_unique<Service>(kernel);
        comm.testRuns = true;
        thread = std::thread([this] {
            { std::unique_lock<std::mutex> l(comm.m); comm.cv.wait(l, [&] { return !comm.testRuns; }); }
            service->run();
            std::unique_lock<std::mutex> l(comm.m);
            comm.ended = comm.testRuns = true;
            comm.cv.notify_all();
        });
        post(MT::COMMAND_APP_NOTIF_GUI_RUN);
        wait(0);
    }
    // The watch dies in the middle of a run (no message, so nothing is saved) and the app is opened `secs` later.
    // The time of day stands still while the kernel's clock runs here, so the run since the last save is added.
    void crash(int32_t day, int64_t secs)
    {
        const auto saved = fs.files;
        const double lost = double(comm.last.stageMs / 1000 - file<Going>(kGoingPath).elapsed / 1000);
        close();
        fs.files = saved;
        comm.at += secs;
        open(day, secs + std::lround(lost));
    }
    void close()
    {
        post(MT::COMMAND_APP_STOP);
        wait(0);
        CHECK(comm.ended);
        thread.join();
    }
    void wait(double secs)
    {
        comm.left = static_cast<uint32_t>(secs * 1000);
        std::unique_lock<std::mutex> l(comm.m);
        comm.testRuns = false;
        comm.cv.notify_all();
        comm.cv.wait(l, [&] { return comm.testRuns; });
    }
    void act(Act a, uint16_t value = 0, const char *text = "", int stage = -1)
    {
        auto *m = new (::operator new(sizeof(CustomMessage::Do))) CustomMessage::Do();
        m->act = a;
        m->stage = stage < 0 ? comm.last.stage : static_cast<Stage>(stage);
        m->value = value;
        std::strncpy(m->text, text, kIdMax);
        comm.in.push_back(m);
        wait(0);
    }
    const Snap &s() const { return comm.last; }
    bool in(Stage x) const { return comm.last.stage == x; }

    // From the year to the first second of the run.
    void begin(const Gpx &g, unsigned seed = 0)
    {
        comm.gpx = &g;
        comm.at = 0;
        comm.moving = false;
        comm.noise = seed ? 3 : 0;
        comm.seed = seed;
        act(Act::BEGIN);
        CHECK(in(Stage::SEARCH));
        wait(5);
        CHECK(in(Stage::READY));
        comm.moving = true;
        act(Act::OPEN);
        CHECK(in(Stage::RUN));
    }
    void runAll(const Gpx &g, unsigned seed = 0)
    {
        begin(g, seed);
        wait(std::floor(g.secs() * comm.stretch));
        act(Act::OPEN);
        CHECK(in(Stage::DONE));
    }
    bool has(const char *path) { return fs.exist(path); }
    template <typename T> T file(const char *path) { static T t; t = T(); CHECK(load(kernel, path, t)); return t; }
    int kept() { int n = 0; for (auto &f : fs.files) n += f.second.exists && f.first.find("Data/k") != std::string::npos; return n; }
};
