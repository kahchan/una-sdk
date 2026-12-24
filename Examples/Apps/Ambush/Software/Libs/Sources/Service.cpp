#include "Service.hpp"

#include "Commands.hpp"

#include <algorithm>
#include <ctime>
#include <iterator>

#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Messages/MessageTypes.hpp"
#include "SDK/SensorLayer/DataParsers/SensorDataParserHeartRate.hpp"
#include "SDK/SensorLayer/SensorDataBatch.hpp"

#define LOG_MODULE_PRX      "Service"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "SDK/UnaLogger/Logger.h"

namespace {
constexpr uint32_t kStartupGraceMs = 5000;
constexpr uint32_t kIdleMs = 60000;
constexpr uint32_t kLightMs = 5000;         // the light comes on with each cue; a four-hour session cannot hold it
constexpr uint32_t kRetryMs = 1000;         // a full message pool: try the snapshot again
constexpr uint32_t kRemindMs = 30000;       // a pause by accident must not stay silent
constexpr uint32_t kPauseEndMs = 600000;    // a pause this long was the end of the session

constexpr uint32_t kRings = 3, kRingMs = 1000;   // the bell at the end, and the time from ring to ring

constexpr uint8_t kZoneLimits = 6;          // the last limit of the watch's heart rate zones is the maximum heart rate
constexpr uint32_t kMaxHrLow = 120, kMaxHrHigh = 230;   // a maximum outside these is not a real one

constexpr const char *kDir = "Data";
constexpr const char *kLengthPath = "Data/length.bin";   // the index in kLengths
constexpr const char *kLearntPath = "Data/learnt.bin";   // there: the first-open screen was read

using Vibro = SDK::Message::RequestVibroPlay;
using Buzzer = SDK::Message::RequestBuzzerPlay;

// What each cue feels and sounds like. Go and ease differ in length, which is easier to tell in a sprint than strength.
struct CueSpec {
    uint8_t       effects;
    Vibro::Note   vibro[5];      // {effect, 0} or {0, pause ms}
    uint8_t       notes;
    Buzzer::Note  buzzer[10];     // {ms, volume, 0, Hz}
};
constexpr uint8_t kLong = Vibro::ALERT_750MS_100, kShort = Vibro::BUZZ_1_100, kClick = Vibro::SHARP_CLICK_100, kSoft = Vibro::SOFT_BUMP_100;
const CueSpec kCues[] = {
    /* GO       */ {1, {{kLong, 0}}, 1, {{700, 100, 0, 2700}}},
    /* EASE     */ {3, {{kShort, 0}, {0, 150}, {kShort, 0}}, 3, {{150, 100, 0, 1500}, {150, 0, 0, 0}, {150, 100, 0, 1500}}},
    /* COOLDOWN */ {1, {{kSoft, 0}}, 1, {{300, 66, 0, 1000}}},
    // One ring of a clockwork bell: a hammer that beats between two pitches.
    /* RING     */ {1, {{kLong, 0}}, 10,
                    {{60, 100, 0, 2700}, {60, 100, 0, 3300}, {60, 100, 0, 2700}, {60, 100, 0, 3300}, {60, 100, 0, 2700},
                     {60, 100, 0, 3300}, {60, 100, 0, 2700}, {60, 100, 0, 3300}, {60, 100, 0, 2700}, {60, 100, 0, 3300}}},
    /* PAUSE    */ {1, {{kClick, 0}}, 2, {{100, 100, 0, 2000}, {100, 100, 0, 1200}}},
    /* WIND     */ {1, {{Vibro::SHARP_TICK_1_100, 0}}, 1, {{10, 66, 0, 2200}}},
};
}

void Service::run()
{
    using S = Ambush::Session;
    static_assert(sizeof kCues / sizeof kCues[0] == CUE_COUNT, "one spec for each cue");
    const uint32_t startTime = mKernel.sys.getTimeMs();
    uint8_t value = 0;
    if (load(kLengthPath, value) && value < Ambush::kLengthCount) {
        mMinutes = Ambush::kLengths[value];
    }
    mFresh = !load(kLearntPath, value);

    while (true) {
        drain();
        onPaused();
        onDone();
        if (mUnsent) {
            snapshot();
        }

        const uint32_t now = mKernel.sys.getTimeMs();
        uint32_t wait = kIdleMs;
        if (mSession.state() == S::RUNNING) {
            wait = mSession.waitMs(now);
        } else if (mSession.state() == S::PAUSED) {
            const uint32_t gone = now - mPausedAt, next = (mReminders + 1) * kRemindMs;
            wait = next > gone ? next - gone : 0;
        } else if (mRings) {
            const uint32_t gone = now - mEndedAt, next = (kRings - mRings) * kRingMs;
            wait = next > gone ? next - gone : 0;
        }
        if (mUnsent) {
            wait = std::min(wait, kRetryMs);
        }
        if (!mGui) {
            const uint32_t elapsed = now - startTime;
            if (elapsed >= kStartupGraceMs) {
                return;   // the GUI never came up
            }
            wait = std::min(wait, kStartupGraceMs - elapsed);
        }

        SDK::MessageBase *msg;
        if (!mKernel.comm.getMessage(msg, wait)) {
            continue;
        }
        const SDK::MessageType::Type type = msg->getType();
        const uint16_t minutes = type == CustomMessage::START ? static_cast<CustomMessage::Start *>(msg)->minutes : 0;
        if (type == SDK::MessageType::EVENT_SENSOR_LAYER_DATA) {
            onHr(*static_cast<SDK::Message::Sensor::EventData *>(msg));
        }
        mKernel.comm.releaseMessage(msg);

        drain();
        const uint32_t at = mKernel.sys.getTimeMs();
        switch (type) {
            case SDK::MessageType::COMMAND_APP_STOP:
            case SDK::MessageType::COMMAND_APP_NOTIF_GUI_STOP:
                mHr.disconnect();
                return;
            case SDK::MessageType::COMMAND_APP_NOTIF_GUI_RUN:
                mGui = true;
                snapshot();
                break;
            case CustomMessage::REFRESH:
                snapshot();
                break;
            case CustomMessage::START:
                start(minutes, at);
                break;
            case CustomMessage::PAUSE:
                if (mSession.state() == S::RUNNING) {
                    mSession.pause(at);
                    mPausedAt = at;
                    mReminders = 0;
                    play(CUE_PAUSE);
                }
                snapshot();
                break;
            case CustomMessage::RESUME:
                if (mSession.state() == S::PAUSED) {
                    mSession.resume(at);
                    if (mSession.plan().phase(mSession.elapsedMs(at) / 1000) == Ambush::HARD) {
                        play(CUE_GO);   // paused inside a burst: the rest of it is still to do
                    }
                }
                snapshot();
                break;
            case CustomMessage::FINISH:
                finish();
                break;
            case CustomMessage::RESET:
                mRings = 0;   // a press stops the bell
                mSession.reset();
                snapshot();
                break;
            case CustomMessage::WIND:
                if (mSession.state() == S::SETUP) {
                    play(CUE_WIND);
                }
                break;
            case CustomMessage::LEARNT:
                mFresh = false;
                save(kLearntPath, 1);
                break;
            default:
                break;
        }
    }
}

void Service::start(uint16_t minutes, uint32_t now)
{
    if (mSession.state() == Ambush::Session::SETUP
        && std::find(std::begin(Ambush::kLengths), std::end(Ambush::kLengths), minutes) != std::end(Ambush::kLengths)) {
        mSession.start(minutes, static_cast<uint32_t>(std::time(nullptr)) * 1000u + now, now);
        mScore = Ambush::Score();
        mTargetBpm = 0;
        if (minutes != mMinutes) {
            mMinutes = minutes;
            save(kLengthPath, static_cast<uint8_t>(std::find(std::begin(Ambush::kLengths), std::end(Ambush::kLengths), minutes) - std::begin(Ambush::kLengths)));
        }
        light();
        LOG_INFO("start %u min, seed %u\n", minutes, static_cast<unsigned>(mSession.seed()));
        snapshot();
        connectHr();   // last: it blocks, and the warm-up has time for it
        return;
    }
    snapshot();
}

// From a pause.
void Service::finish()
{
    if (mSession.state() == Ambush::Session::PAUSED) {
        mSession.finish();
        mScore.finish(mSession.plan());
        mHr.disconnect();
    }
    snapshot();
}

// Asks for whatever is still missing; each cue is a new try.
void Service::connectHr()
{
    if (!mTargetBpm) {
        auto m = SDK::make_msg<SDK::Message::RequestSystemSettings>(mKernel);
        if (m && m.send(100) && m.ok() && m->heartRateCount == kZoneLimits) {
            const uint32_t max = m->heartRateTh[kZoneLimits - 1];
            if (max >= kMaxHrLow && max <= kMaxHrHigh) {
                mTargetBpm = (max * Ambush::kTargetPercent + 50) / 100;
                LOG_INFO("target %u bpm\n", static_cast<unsigned>(mTargetBpm));
            }
        }
    }
    if (mTargetBpm && !mHr.isConnected()) {
        mHr.connect();
    }
}

void Service::onHr(const SDK::Message::Sensor::EventData &event)
{
    if (mSession.state() != Ambush::Session::RUNNING || !mTargetBpm || !mHr.matchesDriver(event.handle)) {
        return;
    }
    const uint32_t sec = mSession.elapsedMs(mKernel.sys.getTimeMs()) / 1000;
    const uint8_t judged = mScore.judged();
    SDK::Sensor::DataBatch batch(event.data, event.count, event.stride);
    for (uint16_t i = 0; i < batch.size(); ++i) {
        SDK::SensorDataParser::HeartRate p(batch[i]);
        // Trust 1-3 is what the Running app accepts.
        if (p.getTrustLevel() >= 1.f && p.getTrustLevel() <= 3.f) {
            mScore.sample(mSession.plan(), sec, static_cast<uint32_t>(p.getBpm()), mTargetBpm);
        }
    }
    if (mScore.judged() != judged) {
        snapshot();
    }
}

// Fires every event that is due, so a late wake-up never loses one.
void Service::drain()
{
    using S = Ambush::Session;
    while (true) {
        const uint32_t now = mKernel.sys.getTimeMs();
        const S::Event e = mSession.poll(now);
        if (e == S::NONE) {
            return;
        }
        static const char *const kName[] = {"", "go", "ease", "cool down", "end"};
        const Cue cue = e == S::GO ? CUE_GO : e == S::EASE ? CUE_EASE : CUE_COOLDOWN;
        if (e == S::END) {
            mEndedAt = now;
            mRings = kRings;
            onDone();
        } else {
            play(cue);
        }
        mScore.advance(mSession.plan(), mSession.elapsedMs(now) / 1000);
        LOG_INFO("%s at %u ms, %u judged\n", kName[e], static_cast<unsigned>(mSession.elapsedMs(now)), mScore.judged());
        snapshot();
        if (e == S::END) {
            mHr.disconnect();
        } else {
            connectHr();   // after the cue: it can block
        }
    }
}

void Service::onPaused()
{
    if (mSession.state() != Ambush::Session::PAUSED) {
        return;
    }
    const uint32_t gone = mKernel.sys.getTimeMs() - mPausedAt;
    if (gone >= kPauseEndMs) {
        finish();
    } else if (gone >= (mReminders + 1) * kRemindMs) {
        mReminders = gone / kRemindMs;
        play(CUE_PAUSE);
    }
}

void Service::onDone()
{
    if (mRings && mKernel.sys.getTimeMs() - mEndedAt >= (kRings - mRings) * kRingMs) {
        --mRings;
        play(CUE_RING);
    }
}

void Service::play(Cue cue)
{
    const CueSpec &c = kCues[cue];
    if (auto m = SDK::make_msg<Vibro>(mKernel)) {
        std::copy(c.vibro, c.vibro + c.effects, m->notes);
        m->notesCount = c.effects;
        m.send();
    }
    if (auto m = SDK::make_msg<Buzzer>(mKernel)) {
        std::copy(c.buzzer, c.buzzer + c.notes, m->notes);
        m->notesCount = c.notes;
        m.send();
    }
    light();
}

void Service::light()
{
    if (auto m = SDK::make_msg<SDK::Message::RequestBacklightSet>(mKernel)) {
        m->brightness = 100;
        m->autoOffTimeoutMs = kLightMs;
        m.send();
    }
}

void Service::snapshot()
{
    mUnsent = mGui;
    if (!mGui) {
        return;
    }
    auto m = SDK::make_msg<CustomMessage::Snapshot>(mKernel);
    if (!m) {
        return;
    }
    const bool setup = mSession.state() == Ambush::Session::SETUP;
    m->state = mSession.state();
    m->minutes = setup ? mMinutes : mSession.plan().minutes;
    m->seed = mSession.seed();
    m->elapsedMs = setup ? 0 : mSession.elapsedMs(mKernel.sys.getTimeMs());
    m->judged = setup ? 0 : mScore.judged();
    if (!setup) {
        std::copy(mScore.missed(), mScore.missed() + Ambush::Score::kBytes, m->missed);
    }
    m->fresh = mFresh;
    mUnsent = !m.send();
}

// One byte. A lost file only means the default.
bool Service::load(const char *path, uint8_t &value)
{
    auto f = mKernel.fs.file(path);
    char c = 0;
    size_t n = 0;
    if (!f || !f->open()) {
        return false;
    }
    const bool ok = f->read(&c, 1, n) && n == 1;
    f->close();
    value = static_cast<uint8_t>(c);
    return ok;
}

void Service::save(const char *path, uint8_t value)
{
    if (!mKernel.fs.mkdir(kDir)) {
        return;
    }
    auto f = mKernel.fs.file(path);
    const char c = static_cast<char>(value);
    size_t n = 0;
    if (f && f->open(true, true)) {
        f->write(&c, 1, n);
        f->close();
    }
}
