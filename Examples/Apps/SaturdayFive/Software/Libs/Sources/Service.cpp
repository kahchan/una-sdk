#include "Service.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iterator>

#include "Clock.hpp"

#include "SDK/AppConfig/AppConfig.hpp"
#include "SDK/Messages/CommandMessages.hpp"
#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Messages/MessageTypes.hpp"
#include "SDK/SensorLayer/DataParsers/SensorDataParserGpsLocation.hpp"
#include "SDK/SensorLayer/SensorDataBatch.hpp"

#define LOG_MODULE_PRX      "Service"
#define LOG_MODULE_LEVEL    LOG_LEVEL_INFO
#include "SDK/UnaLogger/Logger.h"

using namespace Five;

namespace {
constexpr uint32_t kStartupGraceMs = 5000;
constexpr uint32_t kIdleMs = 60000;
constexpr uint32_t kRetryMs = 1000;          // a full message pool: try the snapshot again
constexpr uint32_t kLightMs = 5000;

constexpr uint32_t kSearchMs = 60000;        // then the runner may start on the clock alone
constexpr uint32_t kReadyMs = 30 * 60000;    // nobody waits longer than this for a start
constexpr uint32_t kSettleMs = 2000;         // Open this soon after the start is a double press
constexpr uint32_t kStopMs = 30000;          // "Stop here?" without an answer: the run goes on
constexpr uint32_t kAnswerMs = 10 * 60000;   // the finish without an answer: ink it
constexpr uint32_t kLongestMs = 3 * 3600000;
constexpr uint32_t kSaveMs = 30000;          // the most of a run that a restart can cost
constexpr uint32_t kAwayMs = 10 * 60000;     // off for longer than this: the runner probably stopped
constexpr uint8_t  kGoodFixes = 3;           // the first position of a cold GPS is often far off

constexpr float kNearStart = 150;            // metres from a course's start
constexpr float kSameCourse = 100;           // metres between two runs, on average
constexpr uint16_t kFastestTarget = 15 * 60, kSlowestTarget = 60 * 60, kGuess = 30 * 60;

constexpr const char *kConfigFile = "app_config.json";
constexpr SDK::AppConfig::Field kConfigFields[] = {
    SDK::AppConfig::stringField("runnerId", "", 0, 9),
    SDK::AppConfig::stringField("course1", "", 0, 12),
    SDK::AppConfig::stringField("course2", "", 0, 12),
    SDK::AppConfig::stringField("course3", "", 0, 12),
    SDK::AppConfig::stringField("course4", "", 0, 12),
};
static_assert(kIdMax == 9 && kNameMax == 12 && kNames == 4, "as in kConfigFields and Output/app-manifest.json");

using Vibro = SDK::Message::RequestVibroPlay;
using Buzzer = SDK::Message::RequestBuzzerPlay;

struct CueSpec {
    uint8_t      effects;
    Vibro::Note  vibro[3];      // {effect, 0} or {0, pause ms}
    uint8_t      notes;
    Buzzer::Note buzzer[3];     // {ms, volume, 0, Hz}
};
constexpr uint8_t kLong = Vibro::ALERT_750MS_100, kShort = Vibro::BUZZ_1_100, kClick = Vibro::SHARP_CLICK_100, kSoft = Vibro::SOFT_BUMP_100;
const CueSpec kCues[] = {
    /* READY  */ {1, {{kShort, 0}}, 1, {{120, 66, 0, 2000}}},
    /* NO_FIX */ {1, {{kSoft, 0}}, 1, {{200, 66, 0, 1000}}},
    /* GO     */ {1, {{kLong, 0}}, 1, {{400, 100, 0, 2700}}},
    /* SPLIT  */ {1, {{kShort, 0}}, 1, {{200, 100, 0, 2700}}},
    /* LOST   */ {3, {{kSoft, 0}, {0, 200}, {kSoft, 0}}, 3, {{150, 66, 0, 1000}, {100, 0, 0, 0}, {150, 66, 0, 1000}}},
    /* DONE   */ {3, {{kClick, 0}, {0, 150}, {kLong, 0}}, 2, {{150, 100, 0, 2000}, {400, 100, 0, 2700}}},
};

// "A" and up to 8 digits, however it was typed. False: this is no ID.
bool cleanId(const char *in, char (&out)[kIdMax + 1])
{
    char id[kIdMax + 1] = "A";
    int n = 1;
    if (*in == 'A' || *in == 'a') {
        ++in;
    }
    for (; *in >= '0' && *in <= '9' && n < kIdMax; ++in) {
        id[n++] = *in;
    }
    if (*in || n == 1) {
        return false;
    }
    std::memcpy(out, id, sizeof out);
    return true;
}

float lengthOf(const Track &t)
{
    float d = 0;
    for (int i = 1; i < t.n; ++i) {
        d += distance(t.p[i - 1].at(), t.p[i].at());
    }
    return d;
}

// How far apart two runs are on average, at the same parts of the way. shift: from b's start to a's.
float apart(const Track &a, const Track &b, Pt shift)
{
    constexpr int kChecks = 11;
    const auto placesOf = [](const Track &t, Pt (&out)[kChecks]) {
        const float step = lengthOf(t) / (kChecks - 1);
        float d = 0;
        int k = 0;
        for (int i = 1; i < t.n && k < kChecks; ++i) {
            const Pt p = t.p[i - 1].at(), q = t.p[i].at();
            const float l = distance(p, q);
            for (; k < kChecks && k * step <= d + l; ++k) {
                const float f = l > 0 ? (k * step - d) / l : 0;
                out[k] = {p.x + (q.x - p.x) * f, p.y + (q.y - p.y) * f};
            }
            d += l;
        }
        for (; k < kChecks; ++k) {
            out[k] = t.p[t.n - 1].at();
        }
    };
    if (a.n < 2 || b.n < 2) {
        return 1e9f;
    }
    Pt p[kChecks], q[kChecks];
    placesOf(a, p);
    placesOf(b, q);
    float sum = 0;
    for (int i = 0; i < kChecks; ++i) {
        sum += distance({p[i].x + shift.x, p[i].y + shift.y}, q[i]);
    }
    return sum / kChecks;
}

void move(Track &t, Pt by)
{
    const auto half = [](float v) { return static_cast<int16_t>(std::clamp(v * 2, -32767.f, 32767.f)); };
    for (int i = 0; i < t.n; ++i) {
        const Pt p = t.p[i].at();
        t.p[i].x = half(p.x + by.x);
        t.p[i].y = half(p.y + by.y);
    }
}

void allEstimated(Line &line)
{
    std::memset(line.est, 0xFF, sizeof line.est);
}
}

// --- files ---

void Service::start()
{
    load(mKernel, kStatePath, mState);
    load(mKernel, kCoursesPath, mCourses);
    readConfig();
    if (load(mKernel, kPendingPath, mPending)) {
        // A finished run from before the watch stopped. Its clock is gone, so there is no going on.
        setCourse(mCourses.find(mPending.course));
        setRows();
        mTarget = Splits::even(mState.target);
        mRun.start(nowMs(mKernel), nullptr, {}, kGuess);
        mResumed = true;
        go(Stage::DONE, nowMs(mKernel));
        mKernel.fs.remove(kGoingPath);
    } else {
        resume(nowMs(mKernel));
    }
}

void Service::resume(uint32_t now)
{
    static Going going;
    if (!load(mKernel, kGoingPath, going)) {
        return;
    }
    // The clock of the kernel starts at 0 again; only the time of day says how long the watch was off.
    const int64_t away = (static_cast<int64_t>(utc()) - going.utc) * 1000;
    mRun = going.run;
    mRunDay = going.day;
    mHasPlace = going.hasPlace;
    mSplit = going.split;
    setCourse(mCourses.find(going.course));
    const Track *course = mCourse ? &mLastTrack.track : nullptr;
    if (away < 0 || away + going.elapsed >= kLongestMs) {   // the time of day is wrong, or that run is long over
        mRun.resume(now, going.elapsed, course);
        mRun.mark(now);
        if (mRun.markedSecs() >= 60) {
            keep();
        }
        end(now);
        return;
    }
    const uint32_t elapsed = going.elapsed + static_cast<uint32_t>(away);
    mRunStart = now - elapsed;
    mSaved = now;
    mRun.resume(now, elapsed, course);
    mRun.mark(mRunStart + going.elapsed);
    setRows();
    mTarget = Splits::even(mState.target);
    go(away > kAwayMs ? Stage::SHORT : Stage::RUN, now);
}

void Service::saveGoing(uint32_t now)
{
    static Going going;
    mSaved = now;
    going.elapsed = mRun.elapsed(now);
    going.utc = utc();
    going.day = mRunDay;
    going.course = mCourse ? mCourse->number : kNoCourse;
    going.split = mSplit;
    going.hasPlace = mHasPlace;
    going.run = mRun;
    save(mKernel, kGoingPath, going);
}

// What the phone app wrote. A field left empty there changes nothing here.
void Service::readConfig()
{
    const SDK::AppConfig config(mKernel, kConfigFile, kConfigFields);
    char text[kNameMax + 1];
    State old = mState;
    if (config.getString("runnerId", text, sizeof text)) {
        cleanId(text, mState.id);
    }
    for (int i = 0; i < kNames; ++i) {
        const char key[] = {'c', 'o', 'u', 'r', 's', 'e', static_cast<char>('1' + i), 0};
        if (config.getString(key, text, sizeof text)) {
            std::memcpy(mState.name[i], text, sizeof text);
        }
    }
    if (std::memcmp(old.id, mState.id, sizeof old.id) || std::memcmp(old.name, mState.name, sizeof old.name)) {
        save(mKernel, kStatePath, mState);
    }
}

void Service::writeConfig()
{
    SDK::AppConfig config(mKernel, kConfigFile, kConfigFields);
    if (config.setString("runnerId", mState.id)) {
        config.save();
    }
}

// --- the loop ---

void Service::run()
{
    static_assert(sizeof kCues / sizeof kCues[0] == CUE_COUNT, "one spec for each cue");
    const uint32_t startTime = nowMs(mKernel);
    start();

    while (true) {
        onTime(nowMs(mKernel));
        if (mUnsent) {
            snapshot();
        }
        uint32_t wait = waitMs(nowMs(mKernel));
        if (mUnsent) {
            wait = std::min(wait, kRetryMs);
        }
        if (!mGui) {
            const uint32_t elapsed = nowMs(mKernel) - startTime;
            if (elapsed >= kStartupGraceMs) {
                return;   // the GUI never came up
            }
            wait = std::min(wait, kStartupGraceMs - elapsed);
        }

        SDK::MessageBase *msg;
        if (!mKernel.comm.getMessage(msg, Five::waitMs(wait))) {
            continue;
        }
        const uint32_t now = nowMs(mKernel);
        const SDK::MessageType::Type type = msg->getType();
        switch (type) {
            case SDK::MessageType::EVENT_SENSOR_LAYER_DATA:
                onFix(*static_cast<SDK::Message::Sensor::EventData *>(msg), now);
                break;
            case CustomMessage::DO:
                onDo(*static_cast<CustomMessage::Do *>(msg), now);
                break;
            case SDK::MessageType::COMMAND_APP_NOTIF_GUI_RUN:
                mGui = true;
                snapshot();
                if (mStage != Stage::IDLE && mStage != Stage::DONE && !mGps.isConnected()) {
                    mGps.connect();   // a run from before a restart
                }
                break;
            default:
                break;
        }
        mKernel.comm.releaseMessage(msg);
        if (type == SDK::MessageType::COMMAND_APP_STOP || type == SDK::MessageType::COMMAND_APP_NOTIF_GUI_STOP) {
            if (mStage >= Stage::RUN && mStage != Stage::DONE) {
                saveGoing(now);
            }
            mGps.disconnect();
            return;
        }
    }
}

uint32_t Service::waitMs(uint32_t now) const
{
    switch (mStage) {
        case Stage::IDLE:
            return kIdleMs;
        case Stage::DONE:
        case Stage::READY:
        case Stage::NO_FIX: {
            const uint32_t limit = mStage == Stage::DONE ? kAnswerMs : kReadyMs, gone = now - mSince;
            return limit > gone ? limit - gone : 0;
        }
        case Stage::SEARCH:
            return 1000 - (now - mSearch) % 1000;
        default:
            return 1000 - (now - mRunStart) % 1000;
    }
}

void Service::go(Stage stage, uint32_t now)
{
    mStage = stage;
    mSince = mTold = now;
    snapshot();
}

// What happens without a button.
void Service::onTime(uint32_t now)
{
    const uint32_t gone = now - mSince;
    switch (mStage) {
        case Stage::IDLE:
            return;
        case Stage::SEARCH:
            if (gone >= kSearchMs) {
                play(CUE_NO_FIX);
                go(Stage::NO_FIX, now);
                return;
            }
            break;
        case Stage::NO_FIX:
        case Stage::READY:
            if (gone >= kReadyMs) {
                end(now);
            }
            return;
        case Stage::DONE:
            if (gone >= kAnswerMs) {
                ink();
            }
            return;
        default: {
            if (mRun.tick(now)) {
                play(CUE_LOST);
                snapshot();
            }
            const auto full = static_cast<uint8_t>(std::min(4.f, mRun.metres() / 1000));
            if (full > mSplit) {
                mSplit = full;
                if (mStage == Stage::RUN) {
                    play(CUE_SPLIT);
                    snapshot();
                }
            }
            if (mRun.elapsed(now) >= kLongestMs) {   // nobody is running any more
                mRun.mark(now);
                keep();
                end(now);
                return;
            }
            if (now - mSaved >= kSaveMs) {
                saveGoing(now);
            }
            if (mStage == Stage::STOP && gone >= kStopMs) {
                go(Stage::RUN, now);
            } else if (mStage == Stage::ASK && gone >= kAnswerMs) {
                finish(true, now);
                ink();
                return;
            }
        }
    }
    const uint32_t from = mStage == Stage::SEARCH ? mSearch : mRunStart;
    if ((now - from) / 1000 != (mTold - from) / 1000) {
        mTold = now;
        snapshot();
    }
}

void Service::onFix(const SDK::Message::Sensor::EventData &event, uint32_t now)
{
    if (mStage == Stage::IDLE || mStage == Stage::DONE || !mGps.matchesDriver(event.handle)) {
        return;
    }
    SDK::Sensor::DataBatch batch(event.data, event.count, event.stride);
    if (!batch.size()) {
        return;
    }
    const SDK::SensorDataParser::GpsLocation p(batch[batch.size() - 1]);   // they all came now; the last one is the newest
    if (!p.isCoordinatesValid()) {
        mGoodFixes = 0;
        return;
    }
    mHere = {p.getLatitude(), p.getLongitude()};
    mHereAt = now;
    switch (mStage) {
        case Stage::SEARCH:
        case Stage::NO_FIX:
            if (++mGoodFixes >= kGoodFixes) {
                recognise(mHere);
                mHasPlace = true;
                play(CUE_READY);
                go(Stage::READY, now);
            }
            break;
        case Stage::READY:
            // The runner walks to the start line, or the position settles.
            if (!mHasPlace || !mCourse || distance({}, metresFrom(mCourse->start, mHere)) > kNearStart) {
                const Course *before = mCourse;
                recognise(mHere);
                if (!mHasPlace || mCourse != before) {
                    mHasPlace = true;
                    snapshot();
                }
            }
            break;
        default: {
            const bool was = mRun.lost();
            mRun.fix(now, mHere);
            if (was) {
                snapshot();
            }
        }
    }
}

// --- the buttons ---

void Service::onDo(const CustomMessage::Do &m, uint32_t now)
{
    switch (m.act) {
        case Act::REFRESH:
            snapshot();
            return;
        case Act::LIGHT:
            light(m.value * 1000u);
            return;
        case Act::SEEN:
            mState.seen = 1;
            save(mKernel, kStatePath, mState);
            snapshot();
            return;
        case Act::ID:
            if (cleanId(m.text, mState.id)) {
                save(mKernel, kStatePath, mState);
                writeConfig();
            }
            snapshot();
            return;
        case Act::RIVAL:
            if (mStage == Stage::READY && m.value < mRowCount) {
                mRow = static_cast<uint8_t>(m.value);
                mState.rival = mRows[mRow];
                snapshot();
            }
            return;
        case Act::TARGET:
            if (mStage == Stage::READY) {
                mState.target = std::clamp(m.value, kFastestTarget, kSlowestTarget);
                snapshot();
            }
            return;
        default:
            break;
    }
    if (m.stage != mStage) {   // the press was meant for the screen before
        snapshot();
        return;
    }
    const bool open = m.act == Act::OPEN, back = m.act == Act::BACK, down = m.act == Act::DOWN;
    switch (mStage) {
        case Stage::IDLE:
            if (m.act == Act::BEGIN) {
                mSearch = now;
                mGoodFixes = 0;
                mHasPlace = false;
                setCourse(nullptr);
                go(Stage::SEARCH, now);
                mGps.connect();   // last: it can block
            }
            break;
        case Stage::SEARCH:
            if (back) {
                end(now);
            }
            break;
        case Stage::NO_FIX:
            if (open) {
                assumeLast();
                go(Stage::READY, now);
            } else if (back) {
                mSearch = now;
                go(Stage::SEARCH, now);
            }
            break;
        case Stage::READY:
            if (open) {
                begin(now);
            } else if (back) {
                end(now);
            }
            break;
        case Stage::RUN:
            if (open && mRun.elapsed(now) >= kSettleMs) {
                mRun.mark(now);
                if (mRun.markedLost()) {
                    go(mRun.elapsed(now) >= kAskFromMs ? Stage::ASK : Stage::STOP, now);
                } else if (mRun.metres() >= kFinishM) {
                    finish(true, now);
                } else {
                    go(mRun.metres() >= kNearlyM ? Stage::ASK : Stage::STOP, now);
                }
            }
            break;
        case Stage::STOP:
            if (open) {
                mRun.mark(now);
                go(Stage::SHORT, now);
            } else if (back) {
                go(Stage::RUN, now);
            }
            break;
        case Stage::ASK:
            if (open) {
                finish(true, now);
                ink();
            } else if (down) {
                go(Stage::SHORT, now);
            } else if (back) {
                go(Stage::RUN, now);
            }
            break;
        case Stage::SHORT:
            if (open) {
                keep();
                end(now);
            } else if (down) {
                end(now);
            } else if (back) {
                go(Stage::RUN, now);
            }
            break;
        case Stage::DONE:
            if (open) {
                ink();
            } else if (back && !mResumed) {
                saveGoing(now);
                mKernel.fs.remove(kPendingPath);
                go(Stage::RUN, now);
            }
            break;
    }
}

// --- the course and the rival ---

void Service::setCourse(Course *course)
{
    mCourse = course;
    if (!course || !load(mKernel, Path::track(course->lastSlot).s, mLastTrack)) {
        mLastTrack.track.n = 0;
    }
}

void Service::recognise(Geo at)
{
    Course *best = nullptr;
    float near = kNearStart;
    for (Course &c : mCourses.c) {
        const float d = c.number != kNoCourse ? distance({}, metresFrom(c.start, at)) : near;
        if (d < near) {
            near = d;
            best = &c;
        }
    }
    setCourse(best);
    setRows();
}

void Service::assumeLast()
{
    setCourse(mCourses.find(mState.last.course));
    setRows();
}

void Service::setRows()
{
    mRowCount = 0;
    if (mCourse) {
        mRows[mRowCount++] = Rival::LAST;
        mRows[mRowCount++] = Rival::BEST;
    } else {
        mRows[mRowCount++] = Rival::NONE;
    }
    mRows[mRowCount++] = Rival::TARGET;
    const Rival *row = std::find(mRows, mRows + mRowCount, mState.rival);
    mRow = row == mRows + mRowCount ? 0 : static_cast<uint8_t>(row - mRows);
}

const Splits *Service::rival() const
{
    switch (mRowCount ? mRows[mRow] : Rival::NONE) {
        case Rival::LAST:   return mCourse ? &mCourse->last : nullptr;
        case Rival::BEST:   return mCourse ? &mCourse->best : nullptr;
        case Rival::TARGET: return &mTarget;
        default:            return nullptr;
    }
}

// --- the run ---

void Service::begin(uint32_t now)
{
    mTarget = Splits::even(mState.target);
    const Splits *r = rival();
    mRun.start(now, mCourse ? &mLastTrack.track : nullptr, mCourse ? mCourse->start : Geo(), r ? r->secs : kGuess);
    mHasPlace = mHasPlace && now - mHereAt < kLostMs;
    if (mHasPlace) {
        mRun.fix(now, mHere);
    }
    mRunStart = now;
    mRunDay = today();
    mSplit = 0;
    mResumed = false;
    play(CUE_GO);
    go(Stage::RUN, now);
    save(mKernel, kStatePath, mState);   // the rival and the target
    saveGoing(now);
}

void Service::finish(bool full, uint32_t now)
{
    mPending.magic = Pending::kMagic;
    mPending.day = mRunDay;
    mPending.course = mCourse ? mCourse->number : kNoCourse;
    mPending.hasOrigin = mHasPlace;
    mPending.origin = mRun.origin();
    mRun.finish(full, mPending.track, mPending.splits);
    mYear.year = 0;
    play(CUE_DONE);
    go(Stage::DONE, now);
    if (save(mKernel, kPendingPath, mPending)) {
        mKernel.fs.remove(kGoingPath);
    }
}

void Service::keep()
{
    mRun.finish(false, mPending.track, mPending.splits);
    addKept(mPending.splits, mPending.track, mRunDay);
}

bool Service::addKept(const Splits &splits, const Track &track, int32_t day)
{
    static TrackFile file;
    static Kept kept;
    const KeptRun run{day, splits.secs, splits.metres};
    file.track = track;
    if (!save(mKernel, Path::kept(run).s, file)) {
        return false;
    }
    kept = Kept();
    load(mKernel, kKeptPath, kept);
    KeptRun *const from = kept.run, *end = from + kept.count;
    end = std::remove_if(from, end, [&](const KeptRun &r) { return r.day == day && r.secs == run.secs; });   // the same file
    if (end == from + Kept::kMax) {
        mKernel.fs.remove(Path::kept(*--end).s);
    }
    std::copy_backward(from, end, end + 1);
    *from = run;
    kept.count = static_cast<uint8_t>(end + 1 - from);
    if (!save(mKernel, kKeptPath, kept)) {
        return false;
    }
    ++mFiles;
    ++mKept;
    return true;
}

bool Service::canInk(int32_t day)
{
    const Slot slot = slotOf(day);
    if (mYear.year != slot.year) {
        mYear = Year();
        load(mKernel, Path::year(slot.year).s, mYear);
        mYear.year = slot.year;
    }
    return !mYear.week[slot.week].inked() && (kOtherDaysCount || isSaturday(day));
}

Course &Service::newCourse()
{
    // A free place, or the course that was not run for the longest time.
    Course &c = *std::min_element(std::begin(mCourses.c), std::end(mCourses.c), [](const Course &a, const Course &b) {
        return (a.number == kNoCourse ? INT32_MIN : a.lastDay) < (b.number == kNoCourse ? INT32_MIN : b.lastDay);
    });
    c = Course();
    c.number = ++mCourses.made;
    return c;
}

// Which course was this really? The start alone does not say: two courses can leave from one car park.
Course *Service::settleCourse()
{
    Track &t = mPending.track;
    if (t.n < 2) {
        return nullptr;
    }
    Course *best = nullptr;
    float least = kSameCourse;
    for (Course &c : mCourses.c) {
        const Pt shift = metresFrom(c.start, mPending.origin);
        if (c.number == kNoCourse || distance({}, shift) > 2 * kNearStart || !load(mKernel, Path::track(c.lastSlot).s, mLastTrack)) {
            continue;
        }
        const float d = apart(t, mLastTrack.track, shift);
        if (d < least) {
            least = d;
            best = &c;
        }
    }
    if (best) {
        move(t, metresFrom(best->start, mPending.origin));
        return best;
    }
    if (!mPending.hasOrigin) {
        return nullptr;   // the start is not known, so it cannot be found again
    }
    Course &c = newCourse();
    const Pt from = t.p[0].at();
    c.start = placeAt(mPending.origin, from);
    move(t, {-from.x, -from.y});
    static Calm calm;
    calm.set(t);
    c.fit = fitCourse(calm);
    c.best = mPending.splits;
    return &c;
}

// The finished run becomes this week's line. The files that others point to are written first.
void Service::ink()
{
    const uint32_t now = nowMs(mKernel);
    const int32_t day = mPending.day;
    if (!canInk(day)) {
        if (addKept(mPending.splits, mPending.track, day)) {
            mKernel.fs.remove(kPendingPath);
        }
        end(now);
        return;
    }
    const Slot slot = slotOf(day);
    Week &week = mYear.week[slot.week];
    week = Week();
    week.secs = std::max<uint16_t>(mPending.splits.secs, 1);
    week.day = day;
    Course *c = settleCourse();
    if (c) {
        static Calm calm;
        calm.set(mPending.track);
        lineFor(calm, c->fit, week.line);
        week.course = c->number;
        c->last = mPending.splits;
        if (!c->best.secs || c->last.secs < c->best.secs) {
            c->best = c->last;
        }
        c->lastDay = day;
        c->lastSlot = slot;
        static TrackFile file;
        file.track = mPending.track;
        save(mKernel, Path::track(slot).s, file);
        save(mKernel, kCoursesPath, mCourses);
    } else if (mState.last.line.n) {
        week.line = mState.last.line;   // no track of its own: the last line again, dotted
        allEstimated(week.line);
    } else {
        static Calm calm;
        static Track sample;
        sampleTrack(sample);
        calm.set(sample);
        lineFor(calm, fitCourse(calm), week.line);
        allEstimated(week.line);
    }
    const bool saved = save(mKernel, Path::year(slot.year).s, mYear);
    mState.last = week;
    mState.lastSlot = slot;
    save(mKernel, kStatePath, mState);
    if (saved) {
        mKernel.fs.remove(kPendingPath);
    }
    LOG_INFO("inked %d week %u, course %u, %u s, %u m\n", slot.year, slot.week, week.course, week.secs, mPending.splits.metres);
    ++mFiles;
    ++mInked;
    end(now);
}

void Service::end(uint32_t now)
{
    mGps.disconnect();
    if (mKernel.fs.exist(kGoingPath)) {
        mKernel.fs.remove(kGoingPath);
    }
    mResumed = false;
    mRowCount = 0;
    mCourse = nullptr;
    go(Stage::IDLE, now);
}

// --- to the runner ---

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
    light(kLightMs);
}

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
    const uint32_t now = nowMs(mKernel);
    const bool running = mStage >= Stage::RUN, done = mStage == Stage::DONE;
    m->stage = mStage;
    m->today = today();
    m->slot = slotOf(m->today);
    m->files = mFiles;
    m->inked = mInked;
    m->kept = mKept;
    m->flags = (mState.seen ? Snap::SEEN : 0) | (running && mRun.lost() ? Snap::LOST : 0) | (done && canInk(mPending.day) ? Snap::CAN_INK : 0)
        | (mResumed ? 0 : Snap::CAN_GO_ON) | (mHasPlace ? Snap::HAS_PLACE : 0);
    std::memcpy(m->id, mState.id, sizeof m->id);
    if (mCourse) {
        m->courseNumber = mCourse->number;
        const char *name = mCourse->number <= kNames ? mState.name[mCourse->number - 1] : "";
        if (*name) {
            std::snprintf(m->course, sizeof m->course, "%s", name);
        } else {
            std::snprintf(m->course, sizeof m->course, "Course %u", mCourse->number);
        }
        m->lastIsWeek = m->today - mCourse->lastDay <= 8;
    }
    m->rowCount = mRowCount;
    m->row = mRow;
    for (int i = 0; i < mRowCount; ++i) {
        m->rows[i] = mRows[i];
        m->rowSecs[i] = mRows[i] == Rival::LAST ? mCourse->last.secs : mRows[i] == Rival::BEST ? mCourse->best.secs : mRows[i] == Rival::TARGET ? mState.target : 0;
    }
    m->stageMs = mStage == Stage::SEARCH ? now - mSearch : running && !mResumed ? mRun.elapsed(now) : 0;
    if (running) {
        const Splits *r = rival();
        if (done) {
            m->secs = mPending.splits.secs;
            m->metres = mPending.splits.metres;
            m->gap = r ? static_cast<int16_t>(r->secs - m->secs) : 0;
            m->rivalMetres = r ? r->metres : -1;
        } else {
            const bool question = mStage != Stage::RUN;
            m->secs = question ? mRun.markedSecs() : mRun.elapsed(now) / 1000;
            m->metres = question ? mRun.markedMetres() : mRun.metres();
            m->gap = r ? static_cast<int16_t>(lroundf(r->timeAt(mRun.metres()) - mRun.metresAtMs() / 1000.f)) : 0;
            m->rivalMetres = r ? r->metresAt(mRun.elapsed(now) / 1000.f) : -1;
            m->split = mSplit;
            if (mSplit) {
                const float mine = mRun.timeAt(mSplit) - mRun.timeAt(mSplit - 1);
                m->splitSecs = static_cast<uint16_t>(lroundf(mine));
                m->splitGap = r ? static_cast<int16_t>(lroundf(r->timeAt(mSplit * 1000) - r->timeAt((mSplit - 1) * 1000) - mine)) : 0;
            }
        }
    }
    mUnsent = !m.send();
}
