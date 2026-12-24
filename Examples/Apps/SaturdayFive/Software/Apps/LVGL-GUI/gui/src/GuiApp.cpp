// Buttons, snapshots and one full-screen image. The run lives in the service; Screens.cpp paints. What is shown between two
// runs (the year, one week, the ink, the code, the ID) is decided here.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <new>

#include "lvgl.h"

#include "Commands.hpp"
#include "Store.hpp"

#include "gui/Screens.hpp"

#include "SDK/GUI/Button.hpp"
#include "SDK/Interfaces/ICustomMessageHandler.hpp"
#include "SDK/Interfaces/IGuiLifeCycleCallback.hpp"
#include "SDK/Kernel/KernelProviderGUI.hpp"
#include "SDK/Messages/MessageGuard.hpp"
#include "SDK/Port/LVGL/LvglPort.hpp"

using namespace Five;

namespace {

constexpr uint32_t kSettleMs = 800;       // a press this soon after a new stage was meant for the one before
constexpr uint32_t kHoldMs = 500, kRepeatMs = 180, kMonthMs = 400;
constexpr uint32_t kIntroMs = 6000, kInkMs = 7500, kSplitMs = 5000;
constexpr uint32_t kIdleMs = 60000, kCodeMs = 300000;   // no key for this long closes the app; a run stays open
constexpr uint32_t kSearchMs = 60000;                   // as in Service.cpp
constexpr int kMonth = 4;                 // weeks
constexpr int kTargetStep = 30;           // seconds
constexpr int kNoWeek = -1;

uint16_t sPixels[kPixels];

class Gui : public SDK::Interface::IGuiLifeCycleCallback, public SDK::Interface::ICustomMessageHandler
{
public:
    Gui()
        : mKernel(SDK::KernelProviderGUI::GetInstance().getKernel())
        , mScreen(lv_obj_create(nullptr))
        , mImage(lv_image_create(mScreen))
    {
        lv_obj_set_style_bg_color(mScreen, lv_color_black(), 0);
        lv_obj_set_style_bg_opa(mScreen, LV_OPA_COVER, 0);
        mDsc.header.magic = LV_IMAGE_HEADER_MAGIC;
        mDsc.header.cf = LV_COLOR_FORMAT_RGB565;
        mDsc.header.w = kSize;
        mDsc.header.h = kSize;
        mDsc.header.stride = kSize * 2;
        mDsc.data_size = sizeof sPixels;
        mDsc.data = reinterpret_cast<const uint8_t *>(sPixels);
        lv_image_set_src(mImage, &mDsc);
        lv_timer_create([](lv_timer_t *t) { static_cast<Gui *>(lv_timer_get_user_data(t))->tick(); }, 100, this);
        lv_obj_add_event_cb(mScreen, &Gui::keyCb, LV_EVENT_KEY, this);
        SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(this);
        SDK::LVGL::Port::GetInstance().setCustomMessageHandler(this);
    }

    lv_obj_t *screen() const { return mScreen; }

private:
    enum Key : uint8_t { NO_KEY, OPEN, BACK, UP, DOWN };

    // --- buttons ---

    static void keyCb(lv_event_t *e)
    {
        static_cast<Gui *>(lv_event_get_user_data(e))->onKey(static_cast<uint8_t>(lv_event_get_key(e)));
    }

    // All buttons act on the press: the time of a run is the moment the thumb goes down.
    void onKey(uint8_t code)
    {
        namespace B = SDK::GUI::Button;
        mTouched = lv_tick_get();
        switch (code) {
            case B::R1_PRESS: press(OPEN); break;
            case B::R2_PRESS: press(BACK); break;
            case B::L1_PRESS: press(UP); break;
            case B::L2_PRESS: press(DOWN); break;
            case B::L1_RELEASE:
            case B::L2_RELEASE:
                release();
                break;
            case B::R2_RELEASE:
                // Not before: the launcher must not get the rest of this press.
                mLeaving = mLeaving || mLeaveOnRelease;
                break;
            default:
                break;
        }
    }

    void press(Key key)
    {
        if (!mSynced || lv_tick_elaps(mChanged) < kSettleMs) {
            return;
        }
        if (key == UP || key == DOWN) {
            mHeld = key;
            mHeldAt = mTouched;
            mRepeats = 0;
        }
        if (mSnap.stage == Stage::IDLE) {
            pressAtHome(key);
        } else if (mSnap.stage == Stage::READY && (key == UP || key == DOWN)) {
            // The release picks the next row, because a hold changes the target.
        } else if (key != UP) {
            send(key == OPEN ? Act::OPEN : key == BACK ? Act::BACK : Act::DOWN);
        }
        mDirty = true;
    }

    void release()
    {
        if (mHeld && !mRepeats && mSnap.stage == Stage::READY && mSnap.rowCount) {
            send(Act::RIVAL, static_cast<uint16_t>((mSnap.row + (mHeld == DOWN ? 1 : mSnap.rowCount - 1)) % mSnap.rowCount));
        }
        mHeld = NO_KEY;
    }

    void repeat()
    {
        if (!mHeld || lv_tick_elaps(mHeldAt) < kHoldMs + mRepeats * (mSnap.stage == Stage::IDLE && mScene != Scene::ENTER_ID ? kMonthMs : kRepeatMs)) {
            return;
        }
        ++mRepeats;
        mTouched = lv_tick_get();
        const int way = mHeld == UP ? 1 : -1;
        if (mSnap.stage == Stage::READY && mSnap.rowCount && mSnap.rows[mSnap.row] == Rival::TARGET) {
            send(Act::TARGET, static_cast<uint16_t>(mSnap.rowSecs[mSnap.row] + way * kTargetStep));
        } else if (mSnap.stage == Stage::IDLE && (mScene == Scene::HOME || mScene == Scene::WEEK)) {
            step(way, kMonth);
        } else if (mSnap.stage == Stage::IDLE && mScene == Scene::KEPT && mAt + way >= 0) {
            openKept(mAt + way);
        } else if (mSnap.stage == Stage::IDLE && mScene == Scene::ENTER_ID) {
            turnDigit(way);
        }
    }

    void pressAtHome(Key key)
    {
        switch (mScene) {
            case Scene::INTRO:
                if (key == OPEN) {
                    introDone();
                } else if (key == BACK) {
                    mLeaveOnRelease = true;
                }
                break;
            case Scene::EMPTY:
                if (key == OPEN) {
                    send(Act::BEGIN);
                } else if (key == UP) {
                    openKept(0);
                } else if (key == DOWN) {
                    mScene = *mSnap.id ? Scene::CODE : Scene::ENTER_ID;
                    enter();
                } else if (key == BACK) {
                    mLeaveOnRelease = true;
                }
                break;
            case Scene::HOME:
                if (key == UP && mWeek == latest() && mKept.count) {
                    openKept(0);   // past the last week
                } else if (key == UP || key == DOWN) {
                    step(key == UP ? 1 : -1, 1);
                } else if (key == BACK) {
                    if (mBrowsing) {
                        mBrowsing = false;
                        mWeek = latest();
                    } else {
                        mLeaveOnRelease = true;
                    }
                } else if (atHomeAct() == START) {
                    send(Act::BEGIN);
                } else if (atHomeAct() == CODE) {
                    showCode();
                } else {
                    openWeek();
                }
                break;
            case Scene::WEEK:
                if (key == UP || key == DOWN) {
                    step(key == UP ? 1 : -1, 1);
                } else if (key == BACK) {
                    mScene = Scene::HOME;
                }
                break;
            case Scene::KEPT:
                if (key == UP) {
                    openKept(mAt + 1);
                } else if (key == DOWN && mAt > 0) {
                    openKept(mAt - 1);
                } else if (key == DOWN || key == BACK) {
                    home();
                }
                break;
            case Scene::INK:
                if (key == OPEN) {
                    inkDone();
                }
                break;
            case Scene::CODE:
                if (key == BACK) {
                    home();
                } else if (key == DOWN) {
                    mScene = Scene::ENTER_ID;
                    enter();
                }
                break;
            case Scene::NO_ID:
                if (key == OPEN) {
                    mScene = Scene::ENTER_ID;
                    enter();
                } else if (key == BACK) {
                    home();
                }
                break;
            case Scene::ENTER_ID:
                pressDigit(key);
                break;
            default:
                break;
        }
    }

    // --- the year ---

    enum HomeAct : uint8_t { START, CODE, VIEW };

    HomeAct atHomeAct() const
    {
        if (mBrowsing) {
            return VIEW;
        }
        const Week &w = mYear.week[mSnap.slot.week];
        return !w.inked() ? START : w.day == mSnap.today ? CODE : VIEW;
    }

    int latest() const
    {
        for (int i = kWeeks - 1; i >= 0; --i) {
            if (mYear.week[i].inked()) {
                return i;
            }
        }
        return kNoWeek;
    }

    // To the next week with a run, at least `weeks` away; at the end it goes to the last one there is.
    void step(int way, int weeks)
    {
        int to = mWeek;
        for (int i = mWeek + way; mWeek >= 0 && i >= 0 && i < kWeeks; i += way) {
            if (mYear.week[i].inked()) {
                to = i;
                if ((i - mWeek) * way >= weeks) {
                    break;
                }
            }
        }
        if (mWeek < 0) {
            return;
        }
        mBrowsing = true;
        if (to != mWeek) {
            mWeek = to;
            if (mScene == Scene::WEEK) {
                openWeek();
            }
        }
        mDirty = true;
    }

    void openWeek()
    {
        if (mWeek < 0) {
            return;
        }
        mBrowsing = true;
        mHasTrack = load(mKernel, Path::track({mYear.year, static_cast<uint8_t>(mWeek)}).s, mTrack);
        mScene = Scene::WEEK;
    }

    // One of the runs that are not in the rosette; 0 is the newest.
    void openKept(int i)
    {
        if (i >= mKept.count) {
            return;
        }
        mAt = i;
        mHasTrack = load(mKernel, Path::kept(mKept.run[i]).s, mTrack);
        mScene = Scene::KEPT;
        mDirty = true;
    }

    void home()
    {
        mBrowsing = false;
        mWeek = latest();
        mScene = mState.lastSlot.year ? Scene::HOME : Scene::EMPTY;
        mDirty = true;
    }

    void showCode()
    {
        mScene = *mSnap.id ? Scene::CODE : Scene::NO_ID;
        if (mScene == Scene::CODE) {
            light(0);
        }
        mDirty = true;
    }

    void introDone()
    {
        send(Act::SEEN);
        mIntroSeen = true;
        home();
    }

    void inkDone()
    {
        home();
        showCode();
    }

    void readFiles()
    {
        mState = State();
        load(mKernel, kStatePath, mState);
        mKept = Kept();
        load(mKernel, kKeptPath, mKept);
        mYear = Year();
        load(mKernel, Path::year(mSnap.slot.year).s, mYear);
        mYear.year = mSnap.slot.year;
        Album album;
        for (int i = 0; i < kWeeks; ++i) {
            album.week[i] = mYear.week[i].inked() ? &mYear.week[i].line : nullptr;
        }
        album.count = saturdaysIn(mYear.year);
        album.pencil = mState.last.line.n ? &mState.last.line : nullptr;
        mScreens.setAlbum(album);
        mRimCourse = 0xFFFF;
        mWeek = latest();
        mBrowsing = false;
    }

    // The rim is engraved from the course of the run, or from the last run.
    void setRim()
    {
        const uint16_t number = mSnap.stage == Stage::IDLE ? mState.last.course : mSnap.courseNumber;
        if (number == mRimCourse) {
            return;
        }
        mRimCourse = number;
        const Line *line = mState.last.line.n ? &mState.last.line : nullptr;
        for (const Week &w : mYear.week) {
            if (w.inked() && number != kNoCourse && w.course == number) {
                line = &w.line;
            }
        }
        mScreens.setCourse(line);
    }

    // --- the ID ---

    void enter()
    {
        std::memset(mId, '-', kIdMax);
        mId[kIdMax] = 0;
        std::memcpy(mId, *mSnap.id ? mSnap.id : "A1", std::strlen(*mSnap.id ? mSnap.id : "A1"));
        mDigit = 1;
    }

    void turnDigit(int way)   // Up shows the digit above, which is the smaller one
    {
        static const char kWheel[] = "0123456789-";
        const int size = mDigit > 1 ? 11 : 10;
        const int at = static_cast<int>(std::strchr(kWheel, mId[mDigit]) - kWheel);
        mId[mDigit] = kWheel[(at + size - way) % size];
        mDirty = true;
    }

    void pressDigit(Key key)
    {
        if (key == UP || key == DOWN) {
            turnDigit(key == UP ? 1 : -1);
        } else if (key == BACK) {
            if (mDigit > 1) {
                --mDigit;
            } else {
                home();
            }
        } else if (mDigit < kIdMax - 1 && mId[mDigit] != '-') {
            ++mDigit;
        } else {
            *std::find(mId, mId + kIdMax, '-') = 0;
            if (auto m = SDK::make_msg<CustomMessage::Do>(mKernel)) {
                m->act = Act::ID;
                std::memcpy(m->text, mId, sizeof mId);
                m.send();
            }
            std::memcpy(mSnap.id, mId, sizeof mId);
            showCode();
        }
    }

    // --- time ---

    uint32_t playMs() const { return lv_tick_elaps(mSceneAt); }

    void tick()
    {
        if (!mTold) {
            mTold = send(Act::REFRESH);
        }
        if (!mSynced) {
            return;
        }
        repeat();
        if (mScene != mShown) {
            mShown = mScene;
            mSceneAt = lv_tick_get();
            if (mScene == Scene::INK || mScene == Scene::INTRO) {
                light(kInkMs / 1000 + 5);
            }
            mDirty = true;
        }
        if (mSnap.stage == Stage::IDLE) {
            if (mScene == Scene::INTRO && playMs() >= kIntroMs) {
                introDone();
            } else if (mScene == Scene::INK && playMs() >= kInkMs) {
                inkDone();
            }
            mDirty = mDirty || mScene == Scene::INTRO || mScene == Scene::INK;
        } else if (mSplitShown && lv_tick_elaps(mSplitAt) >= kSplitMs) {
            mSplitShown = false;
            mDirty = true;
        }
        if (mDirty) {
            paint();
        }
        const bool idle = mSnap.stage == Stage::IDLE && mScene != Scene::INK && mScene != Scene::INTRO;
        if (mLeaving || (idle && lv_tick_elaps(mTouched) >= (mScene == Scene::CODE || mScene == Scene::ENTER_ID ? kCodeMs : kIdleMs))) {
            leave();
        }
    }

    void leave()
    {
        SDK::LVGL::Port::GetInstance().setAppLifeCycleCallback(nullptr);
        SDK::LVGL::Port::GetInstance().setCustomMessageHandler(nullptr);
        mKernel.sys.exit();
    }

    // Off screen a run goes on in the service. Without a run tick() closes the app (the port still holds the suspend
    // message here).
    void onSuspend() override { mLeaving = mSnap.stage == Stage::IDLE; }

    void onResume() override
    {
        mLeaving = false;
        mTouched = lv_tick_get();
        mTold = false;
    }

    // --- the service ---

    bool send(Act act, uint16_t value = 0)
    {
        auto m = SDK::make_msg<CustomMessage::Do>(mKernel);
        if (!m) {
            return false;
        }
        m->act = act;
        m->stage = mSnap.stage;
        m->value = value;
        return m.send();
    }

    void light(uint16_t secs) { send(Act::LIGHT, secs); }

    bool customMessageHandler(SDK::MessageBase *msg) override
    {
        if (msg->getType() != CustomMessage::SNAPSHOT) {
            return true;
        }
        const auto &s = *static_cast<CustomMessage::Snapshot *>(msg);
        const bool first = !mSynced, newStage = first || s.stage != mSnap.stage;
        const bool newFiles = first || s.files != mSnap.files || s.slot.year != mSnap.slot.year;
        const bool inked = !first && s.inked != mSnap.inked, kept = !first && s.kept != mSnap.kept;
        if (s.stage == Stage::RUN && s.split > mSnap.split && !first) {
            mSplitShown = true;
            mSplitAt = lv_tick_get();
        }
        mSnap.take(s);
        mSynced = true;
        if (newFiles) {
            readFiles();
        }
        if (newStage) {
            mChanged = mTouched = lv_tick_get();
            mHeld = NO_KEY;
            mSplitShown = mSplitShown && s.stage == Stage::RUN;
            if (s.stage == Stage::IDLE) {
                home();
                if (inked && mWeek >= 0) {
                    mScene = Scene::INK;
                } else if (kept) {
                    openKept(0);
                } else if (!(s.flags & CustomMessage::Snapshot::SEEN) && !mIntroSeen && mScene == Scene::EMPTY) {
                    mScene = Scene::INTRO;
                }
                mShown = Scene::RUN;   // so that tick() starts its clock
            }
        }
        mDirty = true;
        return true;
    }

    // --- the picture ---

    void paint()
    {
        using Snap = CustomMessage::Snapshot;
        mDirty = false;
        View v;
        char title[24], note[24];
        v.secs = mSnap.secs;
        v.km = mSnap.metres / 1000;
        switch (mSnap.stage) {
            case Stage::IDLE: {
                v.scene = mScene;
                v.play = std::min(1.f, playMs() / static_cast<float>(mScene == Scene::INTRO ? kIntroMs : kInkMs));
                v.week = mWeek;
                const Week &w = mWeek >= 0 ? mYear.week[mWeek] : mState.last;
                v.secs = w.secs;
                v.date = dateOf(w.day);
                v.canStep = mWeek >= 0 || mKept.count;
                v.hasKept = mKept.count;
                static const char *const kActs[] = {"Start", "Code", "View"};
                v.act = kActs[atHomeAct()];
                if (mScene == Scene::WEEK) {
                    courseName(w.course, title);
                    v.title = title;
                    v.track = mHasTrack ? &mTrack.track : nullptr;
                }
                if (mScene == Scene::KEPT) {
                    const KeptRun &r = mKept.run[mAt];
                    std::snprintf(title, sizeof title, "%u.%u km", r.metres / 1000u, r.metres / 100u % 10);
                    v.title = title;
                    v.secs = r.secs;
                    v.date = dateOf(r.day);
                    v.track = mHasTrack ? &mTrack.track : nullptr;
                    v.canStep = true;
                }
                v.id = mScene == Scene::ENTER_ID ? mId : mSnap.id;
                v.digit = mDigit;
            } break;
            case Stage::SEARCH:
                v.scene = Scene::FINDING;
                v.play = std::min(1.f, mSnap.stageMs / static_cast<float>(kSearchMs));
                break;
            case Stage::NO_FIX: v.scene = Scene::NO_FIX; break;
            case Stage::READY:
                v.scene = Scene::READY;
                v.title = *mSnap.course ? mSnap.course : mSnap.flags & Snap::HAS_PLACE ? "New course" : "Clock only";
                v.rowCount = mSnap.rowCount;
                v.row = mSnap.row;
                for (int i = 0; i < mSnap.rowCount; ++i) {
                    v.rows[i] = {rivalName(mSnap.rows[i]), mSnap.rowSecs[i]};
                }
                break;
            case Stage::RUN:
                v.scene = Scene::RUN;
                v.lost = mSnap.flags & Snap::LOST;
                v.gap = mSnap.gap;
                v.rivalKm = mSnap.rivalMetres < 0 ? -1 : mSnap.rivalMetres / 1000;
                if (mSplitShown) {
                    v.scene = Scene::SPLIT;
                    v.split = mSnap.split;
                    v.secs = mSnap.splitSecs;
                    if (mSnap.rivalMetres >= 0) {
                        quicker(mSnap.splitGap, note);
                        v.note = note;
                    }
                }
                break;
            case Stage::STOP:
                v.scene = Scene::STOP;
                v.secs = mSnap.stageMs / 1000;   // the clock still runs
                break;
            case Stage::ASK:   v.scene = Scene::ASK; break;
            case Stage::SHORT: v.scene = Scene::SHORT; break;
            case Stage::DONE:
                v.scene = Scene::DONE;
                v.act = mSnap.flags & Snap::CAN_INK ? "Ink" : "Keep";
                v.canGoOn = mSnap.flags & Snap::CAN_GO_ON;
                if (mSnap.rowCount && mSnap.rivalMetres >= 0) {
                    static const char *const kThan[] = {"", "than last week", "than your best", "than the target"};
                    quicker(mSnap.gap, note);
                    v.note = note;
                    v.note2 = mSnap.rows[mSnap.row] == Rival::LAST && !mSnap.lastIsWeek ? "than last time" : kThan[static_cast<int>(mSnap.rows[mSnap.row])];
                } else {
                    v.note = "Your first run here";
                }
                break;
        }
        setRim();
        mScreens.paint(v);
        // The picture is in the second half of sPixels, so this never writes over a pixel that is still to be read.
        for (int k = 0; k < kPixels; ++k) {
            // Two bits a channel, spread over the 5, 6 and 5 bits.
            const uint16_t p = mScreens.canvas.px[k], r = p >> 4 & 3, g = p >> 2 & 3, b = p & 3;
            sPixels[k] = static_cast<uint16_t>((r << 3 | r << 1 | r >> 1) << 11 | (g << 4 | g << 2 | g) << 5 | (b << 3 | b << 1 | b >> 1));
        }
        lv_obj_invalidate(mImage);
    }

    static void quicker(int secs, char (&out)[24])
    {
        const unsigned s = static_cast<unsigned>(std::abs(secs));
        std::snprintf(out, sizeof out, "%u:%02u %s", s / 60, s % 60, secs < 0 ? "slower" : "quicker");
    }

    const char *rivalName(Rival r) const
    {
        switch (r) {
            case Rival::LAST:   return mSnap.lastIsWeek ? "Last week" : "Last time";
            case Rival::BEST:   return "Best here";
            case Rival::TARGET: return "Target";
            default:            return "No rival";
        }
    }

    void courseName(uint16_t number, char (&out)[24]) const
    {
        out[0] = 0;
        if (number != kNoCourse && number <= kNames && *mState.name[number - 1]) {
            std::snprintf(out, sizeof out, "%s", mState.name[number - 1]);
        } else if (number != kNoCourse) {
            std::snprintf(out, sizeof out, "Course %u", number);
        }
    }

    // The values of a snapshot, without its message header.
    struct Held : CustomMessage::Snapshot {
        void take(const CustomMessage::Snapshot &s)
        {
            stage = s.stage; flags = s.flags; files = s.files; inked = s.inked; kept = s.kept; slot = s.slot; today = s.today;
            std::memcpy(id, s.id, sizeof id);
            std::memcpy(course, s.course, sizeof course);
            courseNumber = s.courseNumber; rowCount = std::min<uint8_t>(s.rowCount, 3); row = std::min<uint8_t>(s.row, 2);
            std::copy(s.rows, s.rows + 3, rows);
            std::copy(s.rowSecs, s.rowSecs + 3, rowSecs);
            lastIsWeek = s.lastIsWeek; stageMs = s.stageMs; secs = s.secs; metres = s.metres; rivalMetres = s.rivalMetres;
            gap = s.gap; split = s.split; splitSecs = s.splitSecs; splitGap = s.splitGap;
        }
    };

    const SDK::Kernel &mKernel;
    lv_obj_t *mScreen;
    lv_obj_t *mImage;
    lv_image_dsc_t mDsc = {};
    Screens   mScreens{reinterpret_cast<uint8_t *>(sPixels) + kPixels};
    State     mState;
    Year      mYear;
    TrackFile mTrack;
    Kept      mKept;
    Held      mSnap;

    Scene    mScene = Scene::EMPTY;    // between two runs
    Scene    mShown = Scene::RUN;
    int      mWeek = kNoWeek;
    int      mAt = 0;                  // the kept run on the screen
    char     mId[kIdMax + 1] = {};
    uint8_t  mDigit = 1;
    uint16_t mRimCourse = 0xFFFF;
    Key      mHeld = NO_KEY;           // Up or Down is down
    uint32_t mHeldAt = 0, mRepeats = 0;
    uint32_t mSceneAt = 0;             // GUI tick of the start of mScene
    uint32_t mChanged = 0;             // ... of the last new stage
    uint32_t mTouched = 0;             // ... of the last key, new stage or resume
    uint32_t mSplitAt = 0;
    bool     mSplitShown = false;
    bool     mBrowsing = false;        // Up or Down was pressed: Open shows the week
    bool     mHasTrack = false;
    bool     mIntroSeen = false;       // whatever a late snapshot says
    bool     mSynced = false;          // a snapshot has come
    bool     mTold = true;             // the service got the last refresh request
    bool     mDirty = true;
    bool     mLeaveOnRelease = false, mLeaving = false;
};

alignas(Gui) uint8_t sGuiStorage[sizeof(Gui)];

} // namespace

extern "C" const lv_font_t *una_lvgl_default_font(void)
{
    return &lv_font_montserrat_14;
}

extern "C" void una_lvgl_app_init(void)
{
    Gui *gui = new (sGuiStorage) Gui();
    lv_screen_load(gui->screen());
}
