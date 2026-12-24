#include "Service.hpp"

#include <algorithm>
#include <iterator>

#include "Clock.hpp"
#include "Store.hpp"

#include "SDK/Messages/CommandMessages.hpp"
#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Messages/MessageTypes.hpp"
#include "SDK/SensorLayer/DataParsers/SensorDataParserPressure.hpp"
#include "SDK/SensorLayer/DataParsers/SensorDataParserStepCounter.hpp"
#include "SDK/SensorLayer/SensorDataBatch.hpp"

#define LOG_MODULE_PRX      "Service"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "SDK/UnaLogger/Logger.h"

using namespace Roc;

namespace {
// All day: a sample each 2 s, handed over ten at a time, so that the processor can sleep for 20 s.
constexpr float    kSlowMs = 2000, kFastMs = 1000;
constexpr uint32_t kSlowLatencyMs = 20000;
constexpr uint32_t kMarginMs = 1000;          // for a message on its way

constexpr uint32_t kSaveMs = 60000;           // the most of a climb that a restart can cost
constexpr uint32_t kIdleMs = 10 * 60000;
constexpr uint32_t kRetryMs = 1000, kConnectMs = 30000;
constexpr uint32_t kDeafMs = 10 * 60000;      // no sensor and no GUI for this long: there is nothing to do here
constexpr uint32_t kLightMs = 5000;
constexpr uint32_t kOddMs = 5 * 60000;        // a sample's time stamp this far off is of another clock
constexpr int32_t  kFirstDay = dayOf(2026, 1, 1);   // before it the watch does not know the date yet

using Vibro = SDK::Message::RequestVibroPlay;
}

void Service::run()
{
    load(mKernel, kLogPath, mLog);
    mTriedAt = mDeafSince = mSavedAt = mKernel.sys.getTimeMs();
    listen(mTriedAt);

    while (true) {
        uint32_t now = mKernel.sys.getTimeMs();
        if (!mPressure.isConnected() || !mSteps.isConnected()) {
            if (now - mTriedAt >= kConnectMs) {
                listen(now);
            }
            if (!mPressure.isConnected() && !mGui && now - mDeafSince >= kDeafMs) {
                LOG_INFO("no pressure sensor\n");
                save(now);
                return;
            }
        }
        if (mDirty && now - mSavedAt >= kSaveMs) {
            save(now);
        }
        if (mUnsent) {
            snapshot();
        }

        uint32_t wait = kIdleMs;
        if (!mPressure.isConnected() || !mSteps.isConnected()) {
            wait = kConnectMs;
        }
        if (mDirty) {
            wait = std::min(wait, kSaveMs - std::min(kSaveMs, now - mSavedAt));
        }
        if (mUnsent) {
            wait = std::min(wait, kRetryMs);
        }
        SDK::MessageBase *msg;
        if (!mKernel.comm.getMessage(msg, std::max<uint32_t>(wait, 1))) {
            continue;
        }
        now = mKernel.sys.getTimeMs();
        const SDK::MessageType::Type type = msg->getType();
        switch (type) {
            case SDK::MessageType::EVENT_SENSOR_LAYER_DATA:
                onData(*static_cast<SDK::Message::Sensor::EventData *>(msg), now);
                break;
            case CustomMessage::DO:
                onDo(*static_cast<CustomMessage::Do *>(msg));
                break;
            case SDK::MessageType::COMMAND_APP_NOTIF_GUI_RUN:
            case SDK::MessageType::COMMAND_APP_NOTIF_GUI_STOP:
                mGui = type == SDK::MessageType::COMMAND_APP_NOTIF_GUI_RUN;
                mDeafSince = now;
                listen(now);
                save(now);               // the GUI reads the file
                snapshot();
                break;
            default:
                break;
        }
        mKernel.comm.releaseMessage(msg);
        if (type == SDK::MessageType::COMMAND_APP_STOP) {
            save(now);
            deaf();
            return;
        }
    }
}

// --- the sensors ---

uint32_t Service::latency() const { return mFast ? 0 : kSlowLatencyMs; }

void Service::listen(uint32_t now)
{
    mTriedAt = now;
    if (mFast != mGui) {
        deaf();
        mFast = mGui;
    }
    const float period = mFast ? kFastMs : kSlowMs;
    for (SDK::Sensor::Connection *c : {&mPressure, &mSteps}) {
        if (!c->isConnected()) {
            c->connect(period, latency());
        }
    }
    if (mPressure.isConnected()) {
        mDeafSince = now;
    }
}

void Service::deaf()
{
    mPressure.disconnect();
    mSteps.disconnect();
}

void Service::onData(const SDK::Message::Sensor::EventData &event, uint32_t now)
{
    SDK::Sensor::DataBatch batch(const_cast<SDK::Sensor::Data *>(event.data), event.count, event.stride);
    const auto stamp = [now](uint32_t ms) { return now - ms <= kOddMs ? ms : now; };
    if (mPressure.matchesDriver(event.handle)) {
        for (uint16_t i = 0; i < batch.size(); ++i) {
            const SDK::SensorDataParser::Pressure p(batch[i]);
            if (p.isDataValid()) {
                mClimb.pressure(stamp(p.getTimestamp()), p.getPressure());
            }
        }
        count(now);
        if (mGui) {
            snapshot();
        }
    } else if (mSteps.matchesDriver(event.handle)) {
        for (uint16_t i = 0; i < batch.size(); ++i) {
            const SDK::SensorDataParser::StepCounter p(batch[i]);
            if (p.isDataValid()) {
                mClimb.steps(stamp(p.getTimestamp()), p.getStepCount());
            }
        }
    }
}

// --- the metres ---

int32_t Service::today()
{
    const int32_t day = here().day;
    return day >= kFirstDay || !mLog.today ? day : mLog.today;
}

void Service::count(uint32_t now)
{
    Gain gain;
    bool peak = false, any = false;
    while (mClimb.next(now - latency() - kMarginMs, gain)) {
        const int32_t day = today();
        peak = mLog.add(gain, day, here().minute) || peak;
        any = true;
        LOG_INFO("%s %d dm%s\n", gain.kind == Gain::LIFT ? "lift" : "foot", static_cast<int>(gain.metres * 10), gain.held ? ", held" : "");
    }
    if (!mClimb.hold() && mClimb.live().ready) {
        bool held = false;
        for (const Day &d : mLog.day) {
            held = held || std::any_of(d.row, d.row + d.count, [](const Row &r) { return r.kind == Row::HELD; });
        }
        if (held) {
            peak = mLog.settle() || peak;
            any = true;
        }
    }
    if (any) {
        changed(peak);
    }
}

void Service::changed(bool peak)
{
    mDirty = true;
    if (mGui || peak) {
        save(mKernel.sys.getTimeMs());
        snapshot();
    }
    if (peak) {
        celebrate();
    }
}

void Service::celebrate()
{
    if (auto m = SDK::make_msg<Vibro>(mKernel)) {
        const Vibro::Note notes[] = {{Vibro::ALERT_750MS_100, 0}, {0, 300}, {Vibro::ALERT_750MS_100, 0}};
        std::copy(std::begin(notes), std::end(notes), m->notes);
        m->notesCount = std::size(notes);
        m.send();
    }
    light(kLightMs);
    if (!mGui) {
        // The poster. When the watch says no, it is there at the next open.
        if (auto m = SDK::make_msg<SDK::Message::RequestAppRunGui>(mKernel)) {
            m.send();
        }
    }
}

void Service::save(uint32_t now)
{
    mSavedAt = now;
    if (mDirty) {
        mDirty = !Roc::save(mKernel, kLogPath, mLog);
        ++mFiles;
    }
}

void Service::onDo(const CustomMessage::Do &m)
{
    bool peak = false;
    switch (m.act) {
        case Act::REFRESH:
            snapshot();
            return;
        case Act::LIGHT:
            light(m.value * 1000u);
            return;
        case Act::STARTED:
            mLog.seen = true;
            break;
        case Act::POSTER:
            mLog.shown = std::min(std::max(mLog.shown, m.value), mLog.reached);
            break;
        case Act::LAP:
            peak = mLog.nextLap();
            break;
        case Act::TOGGLE:
            peak = mLog.toggle(m.day, m.value, m.minute);
            break;
    }
    changed(peak);
}

// --- to the wearer ---

void Service::light(uint32_t ms)
{
    if (auto m = SDK::make_msg<SDK::Message::RequestBacklightSet>(mKernel)) {
        m->brightness = 100;
        m->autoOffTimeoutMs = ms;
        m.send();
    }
}

void Service::snapshot()
{
    using Snap = CustomMessage::Snapshot;
    mUnsent = mGui;
    if (!mGui) {
        return;
    }
    auto m = SDK::make_msg<Snap>(mKernel);
    if (!m) {
        return;
    }
    const Live l = mClimb.live();
    m->files = mFiles;
    m->today = today();
    m->flags = (l.ready ? Snap::READY : 0) | (l.hold ? Snap::HOLD : 0) | (l.rising ? Snap::RISING : 0) | (l.lift ? Snap::LIFT : 0)
        | (mPressure.isConnected() ? 0 : Snap::NO_SENSOR);
    m->rate = l.rate;
    m->gain = l.gain;
    m->counted = l.counted;
    mUnsent = !m.send();
}
