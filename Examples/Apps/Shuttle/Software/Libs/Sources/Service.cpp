#include "Service.hpp"

#include "Commands.hpp"

#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <ctime>

#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Messages/SensorLayerMessages.hpp"
#include "SDK/SensorLayer/SensorDataBatch.hpp"
#include "SDK/SensorLayer/DataParsers/SensorDataParserHeartRate.hpp"
#include "SDK/Messages/MessageTypes.hpp"

#define LOG_MODULE_PRX      "Service"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "SDK/UnaLogger/Logger.h"

namespace {
constexpr uint32_t kStartupGraceMs = 5000;
constexpr uint32_t kIdleMs = 60000;
constexpr uint32_t kBacklightMs = 5000;   // the SDK has no "default" timeout; this is what the Running app uses
constexpr uint32_t kSuspendMs = 30000;    // a test off screen for this long has no runner
constexpr uint32_t kRetryMs = 1000;       // a full message pool: try the light and the snapshot again
constexpr uint32_t kHrRetryMs = 5000;
constexpr uint32_t kHrClearMs = 500;      // connect() blocks for up to 200 ms, so it needs this much time before a beep
using Effect = SDK::Message::RequestVibroPlay::Effect;

// The app's own folder. rename() will not replace, so a save goes tmp -> remove old -> rename, and a load falls back to tmp.
constexpr const char *kDir = "Data";
constexpr const char *kPath = "Data/history.bin";
constexpr const char *kTmp = "Data/history.tmp";
}

void Service::run()
{
    const uint32_t startTime = mKernel.sys.getTimeMs();
    loadHistory();

    while (true) {
        drain();
        if (mSuspended && mTest.active() && mKernel.sys.getTimeMs() - mSuspendedAt >= kSuspendMs) {
            endTest();
            endSounds();
        }
        light();
        if (mUnsent) {
            snapshot();
        }
        retryHr();

        const uint32_t now = mKernel.sys.getTimeMs();
        uint32_t wait = kIdleMs;
        if (mTest.active()) {
            const int32_t due = static_cast<int32_t>(mTest.nextDueMs() - now);
            wait = due > 0 ? static_cast<uint32_t>(due) : 0;
            if (mSuspended) {
                const uint32_t gone = now - mSuspendedAt;
                wait = std::min(wait, gone < kSuspendMs ? kSuspendMs - gone : 0);
            }
        }
        if (mUnsent || lightWanted() != mBacklightHeld) {
            wait = std::min(wait, kRetryMs);
        }
        if (!mGui) {
            const uint32_t elapsed = now - startTime;
            if (elapsed >= kStartupGraceMs) {
                return;   // the GUI never came up
            }
            if (kStartupGraceMs - elapsed < wait) {
                wait = kStartupGraceMs - elapsed;
            }
        }

        SDK::MessageBase *msg;
        if (!mKernel.comm.getMessage(msg, wait)) {
            continue;
        }
        const SDK::MessageType::Type type = msg->getType();
        if (type == SDK::MessageType::EVENT_SENSOR_LAYER_DATA && mTest.active()) {
            auto event = static_cast<SDK::Message::Sensor::EventData *>(msg);
            if (mHr.matchesDriver(event->handle)) {
                SDK::Sensor::DataBatch batch(event->data, event->count, event->stride);
                for (uint16_t i = 0; i < batch.size(); ++i) {
                    SDK::SensorDataParser::HeartRate p(batch[i]);
                    // Trust 1-3 is what the Running app accepts.
                    if (p.getTrustLevel() >= 1.f && p.getTrustLevel() <= 3.f && p.getBpm() > mPeakHr) {
                        mPeakHr = p.getBpm() > 255.f ? 255 : static_cast<uint8_t>(p.getBpm());
                    }
                }
            }
        }
        mKernel.comm.releaseMessage(msg);

        drain();
        const uint32_t at = mKernel.sys.getTimeMs();
        if (type == SDK::MessageType::COMMAND_APP_STOP || type == SDK::MessageType::COMMAND_APP_NOTIF_GUI_STOP) {
            mGui = false;
            endTest();
            mHr.disconnect();
            light();
            return;
        }
        if (type == CustomMessage::SUSPEND) {
            if (!mSuspended) {
                mSuspended = true;
                mSuspendedAt = at;
                mAtSuspend = mTest;
            }
            continue;
        }
        if (type == SDK::MessageType::COMMAND_APP_NOTIF_GUI_RUN || SDK::isApplicationSpecificMessage(type)) {
            mSuspended = false;   // every other GUI message comes from a GUI on screen
        }
        if (type == SDK::MessageType::COMMAND_APP_NOTIF_GUI_RUN) {
            mGui = true;
            snapshot();
        } else if (type == CustomMessage::REFRESH) {
            snapshot();
        } else if (type == CustomMessage::HISTORY_REQ) {
            auto m = SDK::make_msg<CustomMessage::HistoryList>(mKernel);
            if (m) {
                m->count = mHistory.size();
                for (uint8_t i = 0; i < mHistory.size(); ++i) {
                    m->results[i] = mHistory[i];
                }
                m.send();
            }
        } else if (type == CustomMessage::RESET) {
            mTest.reset();
            snapshot();
        } else if (type == CustomMessage::START) {
            mTest.start(at);
            mPeakHr = 0;
            drain();   // fires COUNT 5 at once, so the first snapshot has count 5
            connectHr();   // after the buzz: two blocking round trips
        } else if (type == CustomMessage::MISS) {
            const auto r = mTest.miss(at);
            if (r == Shuttle::Test::FIRST_MISS) {
                vibro(Effect::SHARP_TICK_1_100);
                snapshot();
            } else if (r == Shuttle::Test::OUT) {
                endSounds();
                snapshot();
            } else if (mTest.state() == Shuttle::Test::RUNNING) {
                vibro(Effect::BUZZ_1_100);   // rejected: too far from a beep, or this line is already marked
            }
        } else if (type == CustomMessage::STOP) {
            const bool wasRunning = mTest.state() == Shuttle::Test::RUNNING;
            mTest.stop();
            if (wasRunning) {
                endSounds();
            }
            snapshot();
        }
    }
}

// Drains every event that is due; sounds are sent at once, lateness is logged for the proof.
void Service::drain()
{
    using T = Shuttle::Test;
    while (true) {
        const T::Event e = mTest.poll(mKernel.sys.getTimeMs());
        if (e == T::NONE) {
            return;
        }
        switch (e) {
            case T::COUNT: {
                const Note n = {80, 100, 0, 1000};
                buzz(&n, 1);
            } break;
            case T::SHUTTLE: {
                const Note n = {150, 100, 0, 2000};
                buzz(&n, 1);
                vibro(Effect::SOFT_BUMP_100);
            } break;
            case T::LEVEL: {
                const Note n[5] = {{120, 100, 0, 2000}, {80, 0, 0, 0}, {120, 100, 0, 2000}, {80, 0, 0, 0}, {120, 100, 0, 2000}};
                buzz(n, 5);
                vibro(Effect::SHORT_DOUBLE_CLICK_MEDIUM_1_100);
            } break;
            case T::END:
                endSounds();
                break;
            default:
                break;
        }
        if (e == T::LEVEL || e == T::SHUTTLE || e == T::END) {
            const uint32_t k = mTest.firedK();
            const Shuttle::Beep b = Shuttle::beepOf(k);
            const uint32_t late = mKernel.sys.getTimeMs() - mTest.firedAtMs();
            LOG_INFO("beep k=%u L%u S%u late=%ums\n", static_cast<unsigned>(k), b.level, b.shuttle, static_cast<unsigned>(late));
        }
        snapshot();
    }
}

// Ends a test that lost its screen. Off screen, the score is the one at the suspend: nobody could mark a miss after it.
void Service::endTest()
{
    if (!mTest.active()) {
        return;
    }
    if (mSuspended) {
        mTest = mAtSuspend;
    }
    mTest.stop();
    snapshot();
}

// Held from the count-in until the result shows, while the GUI is on screen. mBacklightHeld changes only when the
// message is out, so the loop repeats a failed one.
void Service::light()
{
    const bool hold = lightWanted();
    if (hold == mBacklightHeld) {
        return;
    }
    auto m = SDK::make_msg<SDK::Message::RequestBacklightSet>(mKernel);
    if (!m) {
        return;
    }
    m->brightness = 100;
    m->autoOffTimeoutMs = hold ? 0 : kBacklightMs;
    if (m.send()) {
        mBacklightHeld = hold;
    }
}

void Service::connectHr()
{
    mHrTriedAt = mKernel.sys.getTimeMs();
    mHrUsed = true;
    if (!mHr.isConnected()) {
        mHr.connect();
    }
}

// Costs no wake-up of its own: the beeps wake the loop often enough.
void Service::retryHr()
{
    const uint32_t now = mKernel.sys.getTimeMs();
    if (mTest.active() && !mHr.isConnected() && now - mHrTriedAt >= kHrRetryMs
        && static_cast<int32_t>(mTest.nextDueMs() - now) >= static_cast<int32_t>(kHrClearMs)) {
        connectHr();
    }
}

void Service::loadHistory()
{
    uint8_t buf[Shuttle::History::kFileSize];
    for (const char *path : {kPath, kTmp}) {
        auto f = mKernel.fs.file(path);
        size_t n = 0;
        if (!f || !f->open()) {
            continue;
        }
        const bool ok = f->size() == sizeof buf && f->read(reinterpret_cast<char *>(buf), sizeof buf, n) && n == sizeof buf;
        f->close();
        if (ok && mHistory.decode(buf, n)) {
            if (path == kTmp) {
                // The only good copy: put it in place now, so the next save does not truncate it.
                mKernel.fs.remove(kPath);
                mKernel.fs.rename(kTmp, kPath);
            }
            break;
        }
    }
#ifdef SHUTTLE_SIM
    // SHUTTLE_SIM_SEED=1: the canvas's sample rows (14 DEC 9-3 newest); in memory only.
    if (std::getenv("SHUTTLE_SIM_SEED")) {
        static const uint8_t rows[10][5] = {{9, 11, 6, 1, 178}, {13, 11, 6, 5, 181}, {17, 11, 6, 8, 183}, {21, 11, 7, 4, 184}, {25, 11, 7, 7, 186},
                                            {29, 11, 7, 9, 188}, {3, 12, 8, 2, 190}, {7, 12, 8, 6, 194}, {11, 12, 8, 8, 193}, {14, 12, 9, 3, 196}};
        mHistory = Shuttle::History();
        for (const auto &r : rows) {
            mHistory.add({26, r[1], r[0], r[2], r[3], r[4]});
        }
    }
#endif
}

void Service::saveHistory()
{
    uint8_t buf[Shuttle::History::kFileSize];
    mHistory.encode(buf);
    SDK::Interface::IFileSystem &fs = mKernel.fs;
    if (!fs.mkdir(kDir)) {
        return;
    }
    {
        auto f = fs.file(kTmp);
        size_t written = 0;
        if (!f || !f->open(true, true)) {
            return;
        }
        const bool ok = f->write(reinterpret_cast<const char *>(buf), sizeof buf, written) && written == sizeof buf && f->flush();
        if (!f->close() || !ok) {
            fs.remove(kTmp);
            return;
        }
    }
    if (fs.exist(kPath) && !fs.remove(kPath)) {
        fs.remove(kTmp);
        return;
    }
    fs.rename(kTmp, kPath);
}

void Service::snapshot()
{
    // Every finished test, hold-to-stop included, is saved once; the next DONE is a new test.
    if (mTest.state() != Shuttle::Test::DONE) {
        mSaved = false;
    } else if (!mSaved) {
        mSaved = true;
        const std::time_t utc = std::time(nullptr);
        std::tm t {};
#if defined(_WIN32) || defined(_WIN64)
        localtime_s(&t, &utc);
#else
        localtime_r(&utc, &t);
#endif
        mHistory.add({static_cast<uint8_t>(t.tm_year > 100 ? t.tm_year - 100 : 0), static_cast<uint8_t>(t.tm_mon + 1),
                      static_cast<uint8_t>(t.tm_mday), mTest.scoreLevel(), mTest.scoreShuttle(), mPeakHr});
        saveHistory();
    }
    if (!mTest.active() && mHrUsed) {
        mHrUsed = false;
        mHr.disconnect();
    }
    light();
    mUnsent = mGui;
    if (!mGui) {
        return;
    }
    auto m = SDK::make_msg<CustomMessage::Snapshot>(mKernel);
    if (!m) {
        return;
    }
    const uint32_t now = mKernel.sys.getTimeMs();
    m->state = mTest.state();
    m->count = mTest.count();
    m->warning = mTest.warning();
    if (mTest.state() == Shuttle::Test::RUNNING) {
        m->level = mTest.level();
        m->shuttle = mTest.shuttle();
        m->shuttlesInLevel = mTest.shuttlesInLevel();
        m->startInMs = static_cast<int32_t>(mTest.shuttleStartMs() - now);
        m->endInMs = static_cast<int32_t>(mTest.shuttleEndMs() - now);
    }
    if (mTest.state() == Shuttle::Test::DONE) {
        m->scoreLevel = mTest.scoreLevel();
        m->scoreShuttle = mTest.scoreShuttle();
        m->distance = static_cast<uint16_t>(mTest.distance());
        m->vo2Tenths = static_cast<int16_t>(mTest.vo2Tenths());
        m->peakHr = mPeakHr;
    }
    mUnsent = !m.send();
}

void Service::endSounds()
{
    const Note n = {600, 100, 0, 1500};
    buzz(&n, 1);
    vibro(Effect::ALERT_750MS_100);
}

void Service::buzz(const Note *notes, uint8_t count)
{
    auto m = SDK::make_msg<SDK::Message::RequestBuzzerPlay>(mKernel);
    if (!m) {
        return;
    }
    for (uint8_t i = 0; i < count; ++i) {
        m->notes[i] = notes[i];
    }
    m->notesCount = count;
    m.send();
}

void Service::vibro(Effect effect)
{
    auto m = SDK::make_msg<SDK::Message::RequestVibroPlay>(mKernel);
    if (!m) {
        return;
    }
    m->notes[0].effect = static_cast<uint8_t>(effect);
    m->notes[0].pause = 0;
    m->notesCount = 1;
    m.send();
}
