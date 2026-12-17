#include "Service.hpp"
#include "Commands.hpp"

#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Messages/MessageTypes.hpp"
#include "SDK/Messages/SensorLayerMessages.hpp"
#include "SDK/SensorLayer/DataParsers/SensorDataParserActivityRecognition.hpp"
#include "SDK/SensorLayer/DataParsers/SensorDataParserStepCounter.hpp"
#include "SDK/SensorLayer/SensorDataBatch.hpp"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <type_traits>

#define LOG_MODULE_PRX      "Service"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "SDK/UnaLogger/Logger.h"

using intermezzo::Activity;
using V = SDK::Message::RequestVibroPlay;

namespace {

constexpr uint32_t kIdleMs = 60000;
constexpr uint32_t kBurstMs = 10000;
constexpr char kDayFile[] = "intermezzo.bin";
constexpr char kDayTmp[] = "intermezzo.tmp";
constexpr char kLookFile[] = "look.bin";
constexpr char kWinFile[] = "window.bin";
constexpr char kWinTmp[] = "window.tmp";

const V::Note kDue[] = {{V::SOFT_BUMP_100, 0}, {0, 140}, {V::SOFT_BUMP_100, 0}};
const V::Note kReminder[] = {{V::SHORT_DOUBLE_CLICK_MEDIUM_1_100, 0}};
const V::Note kStart[] = {{V::SHARP_TICK_1_100, 0}};
const V::Note kDone[] = {{V::SHARP_TICK_1_100, 0}, {0, 90}, {V::SHARP_TICK_1_100, 0}, {0, 90}, {V::MEDIUM_CLICK_1_100, 0}};
const V::Note kLater[] = {{V::SOFT_BUMP_100, 0}};

const char *const kEventNames[] = {"Due", "Reminder", "BurstStart", "BurstDone", "Missed", "Closed"};

bool validWindow(int f, int t, int e)
{
    return f >= 20 && f <= 48 && t >= 48 && t <= 95 && t - f >= 4 && (e == 0 || e == 1);
}

struct Saved {
    uint8_t  version;
    uint32_t day;
    intermezzo::Engine engine;
};
static_assert(std::is_trivially_copyable<Saved>::value, "saved as raw bytes");
constexpr uint8_t kSavedVersion = 1;

#ifdef INTERMEZZO_SIM
// INTERMEZZO_SIM_TIME=HH:MM start clock, INTERMEZZO_SIM_SPEED=N fake seconds per real second,
// INTERMEZZO_SIM_DAY=1 feeds tools/replay.py's sample day as the activity sensor,
// INTERMEZZO_SIM_BACKFILL=1 plays the day up to the start time first,
// INTERMEZZO_SIM_NUMBERS=1 shows the GUI's numbers screen,
// INTERMEZZO_SIM_SWAP=1 shows the numbers screen and presses L1 (swaps the look),
// INTERMEZZO_SIM_HOURS=row opens the GUI's HOURS page on that row (0 DAYS, 1 FROM, 2 TO),
// INTERMEZZO_SIM_WINDOW=from,to,every sets the prompt window at start (quarter-hours; not saved, only a SET_WINDOW writes window.bin),
// INTERMEZZO_SIM_COMPLY_DELAY=N makes the sample person start the walk N s after a Due (default 0),
// INTERMEZZO_SIM_KEY=1|2 (GUI) presses R1 (go) or R2 (later) each time a prompt opens,
// INTERMEZZO_SIM_CREDIT=0 turns lunch credit off (the day_test and replay.py parity setting).
uint32_t simSpeed()
{
    static const uint32_t speed = [] {
        const char *s = std::getenv("INTERMEZZO_SIM_SPEED");
        return s && std::atoi(s) > 0 ? static_cast<uint32_t>(std::atoi(s)) : 1u;
    }();
    return speed;
}

uint32_t simSec(uint32_t realSec, uint32_t ms)
{
    static uint32_t start = 0, base = 0;
    static bool known = false;
    if (!known) {
        known = true;
        base = ms;
        int h, m;
        const char *s = std::getenv("INTERMEZZO_SIM_TIME");
        start = s && std::sscanf(s, "%d:%d", &h, &m) == 2 ? h * 3600 + m * 60 : realSec;
    }
    return static_cast<uint32_t>((start + uint64_t(ms - base) * simSpeed() / 1000) % 86400);
}

bool simDay() { return std::getenv("INTERMEZZO_SIM_DAY") != nullptr; }

uint32_t simDelay()
{
    const char *s = std::getenv("INTERMEZZO_SIM_COMPLY_DELAY");
    return s ? static_cast<uint32_t>(std::atoi(s)) : 0;
}

Activity simActivity(uint32_t sec, uint32_t walkFrom, uint32_t walkUntil)
{
    // the work walks are tools/replay.py's; the rest are the canvas's off-hours walks, outside the prompt window
    static const uint16_t walks[][2] = {{425, 431}, {492, 518}, {540, 548}, {602, 605}, {691, 693}, {750, 790}, {898, 901}, {980, 982},
                                        {1060, 1082}, {1110, 1145}, {1210, 1218}};
    bool w = sec >= walkFrom && sec < walkUntil;
    for (auto &x : walks) w |= sec / 60 >= x[0] && sec / 60 < x[1];
    return w ? Activity::Walking : Activity::Still;
}
#endif

} // namespace

Service::Now Service::now()
{
    std::time_t t = time(nullptr);
    std::tm l {};
    localtime_r(&t, &l);
    uint32_t sec = l.tm_hour * 3600 + l.tm_min * 60 + l.tm_sec;
#ifdef INTERMEZZO_SIM
    sec = simSec(sec, mKernel.sys.getTimeMs());
#endif
    uint8_t weekday = (l.tm_wday + 6) % 7;
#ifdef INTERMEZZO_SIM
    if (simDay()) weekday = 0;
#endif
    return {sec, weekday,
            static_cast<uint32_t>((l.tm_year + 1900) * 10000 + (l.tm_mon + 1) * 100 + l.tm_mday)};
}

void Service::run()
{
    LOG_INFO("Started\n");
    load();
#ifdef INTERMEZZO_SIM
    if (const char *w = std::getenv("INTERMEZZO_SIM_WINDOW")) {
        int f, t, e;
        if (std::sscanf(w, "%d,%d,%d", &f, &t, &e) == 3 && validWindow(f, t, e)) mEngine.window = {static_cast<uint8_t>(f), static_cast<uint8_t>(t), e == 1};
    }
    if (const char *credit = std::getenv("INTERMEZZO_SIM_CREDIT")) mEngine.rules.lunchCredit = std::atoi(credit) != 0;
    if (std::getenv("INTERMEZZO_SIM_BACKFILL")) {
        // Plays the sample day up to the start time, so a frame dump at 14:44 has the morning behind it.
        const auto rules = mEngine.rules;
        const auto win = mEngine.window;
        mEngine = intermezzo::Engine();
        mEngine.rules = rules;
        mEngine.window = win;
        for (uint32_t t = 0; t < now().sec; t += 10) {
            if (mEngine.tick(t, 0, simActivity(t, mWalkFrom, mWalkUntil)) & intermezzo::Due) {
                mWalkFrom = t;
                mWalkUntil = t + 130;
                LOG_INFO("backfill due %u\n", t);
            }
        }
    }
#endif
    // ACTIVITY_RECOGNITION reports changes; period 0 and latency 0 leave the rate to the driver (the docs give no units).
    if (!mActivitySensor.connect()) {
        LOG_INFO("ACTIVITY_RECOGNITION not available\n");
    }

    while (true) {
        const Now n = now();
        mSec = n.sec;
        mDay = n.day;
        mWeekday = n.weekday;
#ifdef INTERMEZZO_SIM
        if (simDay()) mActivity = simActivity(n.sec, mWalkFrom, mWalkUntil);
#endif
        onEvents(mEngine.tick(n.sec, n.weekday, mActivity));

        const uint32_t cell = n.sec / 600;
        if (cell != mCell) {
            mCell = cell;
            save();
        }
        if (mGuiUp && (mEngine.burstOn || n.sec < mPushedAt || n.sec - mPushedAt >= 60)) push();

        const bool in = mEngine.window.contains(n.sec, n.weekday);
        uint32_t wait = mEngine.burstOn ? kBurstMs : in ? kIdleMs : (600 - n.sec % 600) * 1000;
#ifdef INTERMEZZO_SIM
        if (simDay() && mEngine.prompt) wait = kBurstMs;   // no sensor event wakes the loop when the sample person starts walking
        wait = std::max<uint32_t>(1, wait / simSpeed());
#endif
        SDK::MessageBase *msg;
        if (!mKernel.comm.getMessage(msg, wait)) {
            continue;
        }
        mSec = now().sec;

        bool stop = false;
        switch (msg->getType()) {
            case SDK::MessageType::COMMAND_APP_STOP:
                stop = true;
                break;

            case SDK::MessageType::COMMAND_APP_NOTIF_GUI_RUN:
                LOG_INFO("GUI is running\n");
                mGuiUp = true;
                push();
                break;

            case SDK::MessageType::COMMAND_APP_NOTIF_GUI_STOP:
                mGuiUp = false;
                break;

            case SDK::MessageType::EVENT_SENSOR_LAYER_DATA: {
                auto *event = static_cast<SDK::Message::Sensor::EventData *>(msg);
                SDK::Sensor::DataBatch batch(event->data, event->count, event->stride);
                if (batch.size() == 0) {
                    break;
                }
                if (mActivitySensor.matchesDriver(event->handle)) {
                    SDK::SensorDataParser::ActivityRecognition p(batch[batch.size() - 1]);
                    if (p.isDataValid()) {
                        mActivity = static_cast<Activity>(static_cast<uint8_t>(p.getID()));
                    }
                } else if (mStepSensor.matchesDriver(event->handle)) {
                    SDK::SensorDataParser::StepCounter p(batch[batch.size() - 1]);
                    if (p.isDataValid()) {
                        if (!mHaveStepBase) {
                            mHaveStepBase = true;
                            mStepBase = p.getStepCount();
                        }
                        mBurstSteps = p.getStepCount() - mStepBase;
                    }
                }
            } break;

            case CustomMessage::GO:
                if (mEngine.prompt) onEvents(mEngine.go(mSec));
                break;

            case CustomMessage::LATER: {
                const bool was = mEngine.snoozed;
                const uint8_t ev = mEngine.later(mSec);
                if (!was && mEngine.snoozed) {
                    vibro("later", kLater);
                }
                onEvents(ev);
                push();
            } break;

            case CustomMessage::SWAP_LOOK:
                mLook ^= 1;
                LOG_INFO("look %u\n", static_cast<unsigned>(mLook));
                saveLook();
                push();
                break;

            case CustomMessage::SET_WINDOW: {
                const auto *m = static_cast<CustomMessage::SetWindow *>(msg);
                if (validWindow(m->from, m->to, m->everyDay)) {
                    mEngine.window = {m->from, m->to, m->everyDay == 1};
                    saveWindow();
                    vibro("window", kStart);
                    push();
                }
            } break;

            default:
                break;
        }
        mKernel.comm.releaseMessage(msg);
        if (stop) {
            break;
        }
    }

    LOG_INFO("Stopping\n");
    save();
    mActivitySensor.disconnect();
    mStepSensor.disconnect();
}

template <size_t N>
void Service::vibro(const char *what, const V::Note (&notes)[N])
{
    static_assert(N <= V::skMaxNotes, "vibro notes");
    auto msg = SDK::make_msg<V>(mKernel);
    if (!msg) {
        return;
    }
    std::memcpy(msg->notes, notes, sizeof(notes));
    msg->notesCount = N;
    msg.send();
    LOG_INFO("%02u:%02u:%02u vibro %s\n", mSec / 3600, mSec / 60 % 60, mSec % 60, what);
}

void Service::onEvents(uint8_t ev)
{
    using namespace intermezzo;
    if (!ev) {
        return;
    }
    for (unsigned i = 0; i < sizeof(kEventNames) / sizeof(kEventNames[0]); ++i) {
        if (ev & (1u << i)) {
            LOG_INFO("%02u:%02u:%02u event %s\n", mSec / 3600, mSec / 60 % 60, mSec % 60, kEventNames[i]);
        }
    }
    if (ev & Due) {
        vibro("due", kDue);
        requestGui();
#ifdef INTERMEZZO_SIM
        mWalkFrom = mSec + simDelay();
        mWalkUntil = mWalkFrom + 130;
#endif
    }
    if (ev & Reminder) {
        vibro("reminder", kReminder);
    }
    if (ev & BurstStart) {
        vibro("burst start", kStart);
        mHaveStepBase = false;
        mBurstSteps = 0;
        mStepSensor.connect();
    }
    if (ev & BurstDone) {
        vibro("burst done", kDone);
    }
    if (!mEngine.burstOn && (ev & (BurstDone | Closed))) {
        mStepSensor.disconnect();
    }
    push();
}

void Service::requestGui()
{
    SDK::make_msg<SDK::Message::RequestAppRunGui>(mKernel).send();
    LOG_INFO("%02u:%02u:%02u RequestAppRunGui\n", mSec / 3600, mSec / 60 % 60, mSec % 60);
}

void Service::push()
{
    if (!mGuiUp) {
        return;
    }
    auto msg = SDK::make_msg<CustomMessage::Snapshot>(mKernel);
    if (!msg) {
        return;
    }
    const intermezzo::Engine &e = mEngine;
    std::memcpy(msg->d.log, e.log, sizeof(msg->d.log));
    msg->d.sec = mSec;
    msg->d.sitMin = e.sitMin();
    msg->d.longestMin = e.longestMin();
    msg->d.breaks = e.breaks;
    msg->d.prompts = e.prompts;
    msg->d.taken = e.taken;
    msg->d.steps = mBurstSteps;
#ifdef INTERMEZZO_SIM
    if (simDay()) msg->d.steps = e.filled * 14;   // the mock has no step counter
#endif
    msg->d.flags = (e.prompt ? CustomMessage::F_PROMPT : 0) | (e.snoozed ? CustomMessage::F_SNOOZED : 0) | (e.burstOn ? CustomMessage::F_BURST : 0);
    msg->d.filled = e.burstOn ? e.filled : 0;
    msg->d.weekday = mWeekday;
    msg->d.look = mLook;
    msg->d.winFrom = e.window.from;
    msg->d.winTo = e.window.to;
    msg->d.everyDay = e.window.everyDay;
    msg.send();
    mPushedAt = mSec;
}

bool Service::writeAtomic(const char *tmp, const char *dst, const void *data, size_t len)
{
    auto file = mKernel.fs.file(tmp);
    size_t bw = 0;
    bool ok = file && file->open(true, true) && file->write(static_cast<const char *>(data), len, bw) && bw == len;
    if (file) {
        file->close();
    }
    // rename() will not replace, so a crash between remove and rename leaves only the tmp file, which load() also reads
    return ok && (!mKernel.fs.exist(dst) || mKernel.fs.remove(dst)) && mKernel.fs.rename(tmp, dst);
}

void Service::saveWindow()
{
    const intermezzo::Window &w = mEngine.window;
    const uint8_t b[3] = {w.from, w.to, w.everyDay};
    LOG_INFO("save window %u %u %u %s\n", b[0], b[1], b[2], writeAtomic(kWinTmp, kWinFile, b, sizeof b) ? "ok" : "FAILED");
}

void Service::save()
{
    Saved s {};
    s.version = kSavedVersion;
    s.day = mDay;
    s.engine = mEngine;
    const bool ok = writeAtomic(kDayTmp, kDayFile, &s, sizeof(s));
    LOG_INFO("%02u:%02u:%02u save %s day=%u prompts=%u taken=%u breaks=%u longest=%u\n", mSec / 3600, mSec / 60 % 60, mSec % 60,
             ok ? "ok" : "FAILED", mDay, mEngine.prompts, mEngine.taken, mEngine.breaks, mEngine.longestMin());
}

bool Service::readSaved(const char *path, void *out, size_t len)
{
    size_t br = 0;
    auto file = mKernel.fs.file(path);
    const bool ok = file && file->exist() && file->size() == len && file->open() && file->read(static_cast<char *>(out), len, br) && br == len;
    if (file) {
        file->close();
    }
    return ok;
}

void Service::load()
{
    const Now n = now();
    mSec = n.sec;
    mDay = n.day;
    mCell = n.sec / 600;

    Saved s;
    if ((readSaved(kDayFile, &s, sizeof(s)) || readSaved(kDayTmp, &s, sizeof(s))) && s.version == kSavedVersion && s.day == n.day) {
        const auto rules = mEngine.rules;
        const auto win = mEngine.window;
        mEngine = s.engine;
        mEngine.rules = rules;
        mEngine.window = win;
        mEngine.resume();
        LOG_INFO("load ok day=%u prompts=%u taken=%u breaks=%u longest=%u sit=%u\n", s.day, mEngine.prompts, mEngine.taken,
                 mEngine.breaks, mEngine.longestMin(), mEngine.sitMin());
    } else {
        LOG_INFO("load: nothing for today\n");
    }

    uint8_t b[3];
    if (readSaved(kWinFile, b, sizeof b) || readSaved(kWinTmp, b, sizeof b)) {
        if (validWindow(b[0], b[1], b[2])) {
            mEngine.window = {b[0], b[1], b[2] == 1};
            LOG_INFO("load window %u %u %u\n", b[0], b[1], b[2]);
        }
    }

    if (readSaved(kLookFile, &mLook, 1)) {
        mLook &= 1;
        LOG_INFO("load look %u\n", static_cast<unsigned>(mLook));
    }
}

void Service::saveLook()
{
    auto file = mKernel.fs.file(kLookFile);
    size_t bw = 0;
    const bool ok = file && file->open(true, true) && file->write(reinterpret_cast<const char *>(&mLook), 1, bw) && bw == 1;
    if (file) {
        file->close();
    }
    LOG_INFO("save look %u %s\n", static_cast<unsigned>(mLook), ok ? "ok" : "FAILED");
}
