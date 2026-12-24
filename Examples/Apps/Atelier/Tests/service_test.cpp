// Runs the real Service::run() against a fake kernel that loses messages, refuses sensors and fails reads.

#include "FakeKernel.hpp"

#include "AtelierShared.hpp"
#include "Commands.hpp"
#include "Service.hpp"

#include "SDK/Kernel/KernelProviderService.hpp"
#include "SDK/Messages/CommandMessages.hpp"
#include "SDK/Messages/SensorLayerMessages.hpp"

#include <algorithm>
#include <new>
#include <vector>

using namespace CustomMessage;
using SDK::Sensor::Type;

namespace {

constexpr uint32_t kMinute = 60000;
constexpr std::time_t kNoon = 1798113600;       // 2026-12-24 12:00:00 UTC
constexpr std::time_t kBeforeMidnight = kNoon + 12 * 3600 - 300;   // 23:55
constexpr uint8_t kNextDayFace = (1798156800 / 86400) % 8;         // 2026-12-25 in the rotation

// What the GUI would show, by MainScreen's rules: a new face hides every needle until the next Values.
struct Shown {
    int      face = -1, hour = -1, minute = -1;
    uint16_t value[3] = {kNoData, kNoData, kNoData};
};

struct World : FakeKernel {
    Shown                   gui;
    bool                    guiUp = false;
    std::map<uint32_t, int> loseSends;       // message type -> how many sends still fail
    std::map<Type, int>     refuseConnects;  // sensor -> how many connects still fail
    std::map<Type, int>     connects;
    std::map<Type, float>   period;
    std::map<Type, std::vector<float>> onConnect;   // the sample a sensor publishes when it is connected

    World(std::time_t start = kNoon)
    {
        gWallStart = start;
        gClock = &sys;
        comm.onSend = [this](SDK::MessageBase *m) { return send(m); };
        at(100, [this] {
            guiUp = true;
            auto *m = make<SDK::MessageID>();
            m->setType(SDK::MessageType::COMMAND_APP_NOTIF_GUI_RUN);
            return m;
        });
    }

    static uint32_t handle(Type t) { return static_cast<uint32_t>(t) % 200 + 1; }

    bool send(SDK::MessageBase *m)
    {
        const auto type = m->getType();
        if (auto it = loseSends.find(type); it != loseSends.end() && it->second > 0) {
            --it->second;
            return false;
        }
        if (type == SDK::MessageType::REQUEST_SENSOR_LAYER_GET_DEFAULT) {
            auto *r = static_cast<SDK::Message::Sensor::RequestDefault *>(m);
            mType[handle(r->id)] = r->id;
            r->handle = handle(r->id);
        } else if (type == SDK::MessageType::REQUEST_SENSOR_LAYER_CONNECT) {
            auto *r = static_cast<SDK::Message::Sensor::RequestConnect *>(m);
            const Type t = mType.at(r->handle);
            ++connects[t];
            period[t] = r->period;
            if (refuseConnects[t] > 0) {
                --refuseConnects[t];
                m->setResult(SDK::MessageResult::FAIL);
            } else if (onConnect.count(t)) {
                sample(sys.nowMs, t, onConnect[t]);
            }
        } else if (type == SDK::MessageType::REQUEST_SYSTEM_SETTINGS) {
            auto *r = static_cast<SDK::Message::RequestSystemSettings *>(m);
            r->steps = 10000; r->activityMin = 30; r->floors = 10;
        } else if (guiUp) {
            if (type == FACE) {
                gui.face = static_cast<Face *>(m)->index;
                std::fill(gui.value, gui.value + 3, kNoData);
            } else if (type == TIME) {
                gui.hour = static_cast<Time *>(m)->hour;
                gui.minute = static_cast<Time *>(m)->minute;
            } else if (type == VALUES) {
                std::copy_n(static_cast<Values *>(m)->value, 3, gui.value);
            }
        }
        return true;
    }

    // Counters travel as integers, everything else as float.
    void sample(uint32_t ms, Type t, std::vector<float> v)
    {
        at(ms, [t, v] {
            using SDK::Message::Sensor::EventData;
            void *p = std::calloc(1, sizeof(EventData) + v.size() * 4);
            auto *e = new (p) EventData();
            e->handle = handle(t);
            e->count = 1;
            e->stride = static_cast<uint32_t>(sizeof(SDK::Sensor::Data) + (v.size() - 1) * 4);
            const bool isFloat = t == Type::HEART_RATE_METRICS_DAILY || t == Type::BATTERY_LEVEL || t == Type::ALTIMETER;
            for (size_t i = 0; i < v.size(); ++i) {
                if (isFloat) e->data[0].mValue[i].f = v[i];
                else e->data[0].mValue[i].u32 = static_cast<uint32_t>(v[i]);
            }
            return e;
        });
    }

    void pick(int face) { fs.seedFile("../SharedData/atelier.json", "{\"face\":" + std::to_string(face) + "}\n"); }

    void run(uint32_t untilMs)
    {
        type(untilMs, SDK::MessageType::COMMAND_APP_STOP);
        // Service's sensor connections take the kernel from this process-wide provider, which is set once.
        alignas(SDK::Kernel) static unsigned char slot[sizeof(SDK::Kernel)];
        SDK::Kernel *shared = new (slot) SDK::Kernel(kernel);
        SDK::KernelProviderService::CreateInstance(shared);
        Service service(*shared);
        service.run();
    }

private:
    std::map<uint32_t, Type> mType;
};

void lostFaceIsSentAgain()
{
    World w(kBeforeMidnight);
    w.onConnect[Type::STEP_COUNTER_DAILY] = {5000};
    w.onConnect[Type::ACTIVITY_TIME_DAILY] = {15};
    w.onConnect[Type::FLOOR_COUNTER_DAILY] = {5, 0};
    w.onConnect[Type::HEART_RATE_METRICS_DAILY] = {70, 58};
    w.onConnect[Type::BATTERY_LEVEL] = {50};
    w.onConnect[Type::ALTIMETER] = {340};
    w.check(4 * kMinute, [&] { w.loseSends[FACE] = 4; });   // Values get through before the Face does
    w.check(9 * kMinute + 30000, [&] {
        CHECK_EQ(w.gui.face, kNextDayFace);
        CHECK(w.gui.value[0] != kNoData);   // a Face hides the needles, so its values must follow it
    });
    w.run(6 * 60 * kMinute);
    CHECK_EQ(w.gui.face, kNextDayFace);
}

void lostTimeAndValuesAreSentAgain()
{
    World w;
    w.pick(1);
    w.check(200, [&] { w.loseSends[VALUES] = 1; });
    w.sample(300, Type::STEP_COUNTER_DAILY, {5000});
    w.check(2 * kMinute, [&] { CHECK_EQ(w.gui.value[0], 500); });
    w.check(4 * kMinute + 30000, [&] { w.loseSends[TIME] = 1; });
    w.type(5 * kMinute + 2000, REFRESH + 0x40);   // an unrelated message wakes the service
    w.check(5 * kMinute + 3000, [&] { CHECK_EQ(w.gui.minute, 5); });
    w.run(6 * kMinute);
}

void newGuiGetsEverything()
{
    World w;
    w.pick(3);
    w.sample(50, Type::HEART_RATE_METRICS_DAILY, {70, 58});   // published before the GUI is there to see it
    w.check(1000, [&] {
        CHECK_EQ(w.gui.face, FACE_DOCTOR);
        CHECK_EQ(w.gui.hour, 12);
        CHECK_EQ(w.gui.value[0], 58);
    });
    w.run(2000);
}

void refusedSensorIsRetried()
{
    World w;
    w.pick(4);   // Track: two sensors
    w.refuseConnects[Type::ACTIVITY_TIME_DAILY] = 3;
    w.onConnect[Type::ACTIVITY_TIME_DAILY] = {15};
    w.onConnect[Type::FLOOR_COUNTER_DAILY] = {5, 0};
    w.check(5 * kMinute, [&] {
        CHECK_EQ(w.gui.value[0], 500);
        CHECK_EQ(w.gui.value[1], 500);
    });
    w.run(60 * kMinute);
    CHECK_EQ(w.connects[Type::ACTIVITY_TIME_DAILY], 4);
    CHECK_EQ(w.connects[Type::FLOOR_COUNTER_DAILY], 1);   // a connected sensor is left alone
}

void noSampleIsNotZero()
{
    World w;
    w.pick(6);   // Tricompax: steps, floors, active
    w.check(1000, [&] { for (uint16_t v : w.gui.value) CHECK_EQ(v, kNoData); });
    w.sample(2000, Type::STEP_COUNTER_DAILY, {0});
    w.sample(2000, Type::FLOOR_COUNTER_DAILY, {0, 0});
    w.sample(2000, Type::ACTIVITY_TIME_DAILY, {0});
    w.check(3000, [&] { for (uint16_t v : w.gui.value) CHECK_EQ(v, 0); });
    w.run(4000);
}

void sampleCountsWhenTheConnectReplyIsLost()
{
    World w;
    w.pick(1);
    w.refuseConnects[Type::STEP_COUNTER_DAILY] = 1000;   // the kernel registered it, but the reply never came
    w.sample(1000, Type::STEP_COUNTER_DAILY, {2500});
    w.check(2000, [&] { CHECK_EQ(w.gui.value[0], 250); });
    w.run(3000);
}

void faceChangeDropsOldReadings()
{
    World w;
    w.pick(3);
    w.sample(1000, Type::HEART_RATE_METRICS_DAILY, {70, 58});
    w.check(2000, [&] { CHECK_EQ(w.gui.value[0], 58); w.pick(7); });
    w.type(2100, REFRESH);
    w.sample(3000, Type::BATTERY_LEVEL, {72});
    w.check(4000, [&] { CHECK_EQ(w.gui.face, FACE_DRIVER); CHECK_EQ(w.gui.value[0], 720); w.pick(3); });
    w.type(4100, REFRESH);
    w.check(5000, [&] { CHECK_EQ(w.gui.face, FACE_DOCTOR); CHECK_EQ(w.gui.value[0], kNoData); w.pick(7); });
    w.type(5100, REFRESH);
    w.check(6000, [&] { CHECK_EQ(w.gui.face, FACE_DRIVER); CHECK_EQ(w.gui.value[0], kNoData); });
    w.run(7000);
}

void pilotSamplesOnceAMinute()
{
    World w;
    w.pick(8);
    const float alt[] = {100, 130, 230, 130, 100, 110};   // +30 climbed, +100 is a sensor jump, -100, -30, +10 climbed
    for (int i = 0; i < 6; ++i) {
        w.sample(1000 + i * kMinute, Type::ALTIMETER, {alt[i]});
    }
    w.run(7 * kMinute);
    CHECK_EQ(w.period[Type::ALTIMETER], 60000);
    CHECK_EQ(w.gui.value[0], 110);
    CHECK_EQ(w.gui.value[1], 40);
}

void choiceIsPolledOnlyAfterAFailedRead()
{
    {
        World w;
        w.pick(2);
        int before = 0;
        w.check(1000, [&] { before = w.fs.opened; });
        w.run(60 * kMinute);
        CHECK_EQ(w.gui.face, FACE_DIVER);
        CHECK_EQ(w.fs.opened, before);
    }
    {
        World w;
        w.pick(2);
        w.fs.failReads = true;
        w.check(3 * kMinute, [&] { w.fs.failReads = false; });
        w.check(5 * kMinute, [&] { CHECK_EQ(w.gui.face, FACE_DIVER); });
        w.run(6 * kMinute);
    }
    {
        World w;   // a failed read on resume keeps the last good face, then follows the new one
        w.pick(2);
        w.check(kMinute, [&] { w.pick(5); w.fs.failReads = true; });
        w.type(kMinute + 1, REFRESH);
        w.check(2 * kMinute, [&] { CHECK_EQ(w.gui.face, FACE_DIVER); w.fs.failReads = false; });
        w.run(5 * kMinute);
        CHECK_EQ(w.gui.face, FACE_PANDA);
    }
}

void clockBefore1970()
{
    setenv("TZ", "XXX10", 1);   // ten hours behind UTC, so a reset clock reads 31 Dec 1969
    tzset();
    World w(0);
    w.run(2000);
    CHECK_EQ(w.gui.face, 7);
    CHECK_EQ(AtelierShared::faceForDay(-8, 8), 0);
    CHECK_EQ(AtelierShared::faceForDay(-9, 8), 7);
    CHECK_EQ(AtelierShared::faceForDay(20811, 8), 20811 % 8);
    setenv("TZ", "UTC0", 1);
    tzset();
}

void saveReportsWhatAtelierWillRead()
{
    FakeFs fs;
    CHECK(AtelierShared::writeFace(fs, 3));
    CHECK_EQ(AtelierShared::readFace(fs), 3);
    fs.failRenames = true;   // the choice is only in the temporary, which readFace accepts
    CHECK(AtelierShared::writeFace(fs, 5));
    CHECK_EQ(AtelierShared::readFace(fs), 5);
    fs.failRenames = false;
    CHECK(AtelierShared::writeFace(fs, 6));
    fs.failRemoves = true;   // the old file stays in charge
    CHECK(!AtelierShared::writeFace(fs, 1));
    CHECK_EQ(AtelierShared::readFace(fs), 6);
}

} // namespace

int main()
{
    setenv("TZ", "UTC0", 1);
    tzset();
    const struct { const char *name; void (*run)(); } tests[] = {
#define T(f) {#f, f}
        T(lostFaceIsSentAgain), T(lostTimeAndValuesAreSentAgain), T(newGuiGetsEverything), T(refusedSensorIsRetried),
        T(noSampleIsNotZero), T(sampleCountsWhenTheConnectReplyIsLost), T(faceChangeDropsOldReadings),
        T(pilotSamplesOnceAMinute), T(choiceIsPolledOnlyAfterAFailedRead), T(clockBefore1970), T(saveReportsWhatAtelierWillRead),
#undef T
    };
    int bad = 0;
    for (const auto &t : tests) {
        const int before = gFailures;
        t.run();
        const bool ok = gFailures == before;
        bad += !ok;
        std::printf("%s %s\n", ok ? "ok  " : "FAIL", t.name);
    }
    return bad ? 1 : 0;
}
