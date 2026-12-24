#ifndef SERVICE_HPP
#define SERVICE_HPP

#include "SDK/Kernel/Kernel.hpp"
#include "SDK/Messages/SensorLayerMessages.hpp"
#include "SDK/SensorLayer/SensorConnection.hpp"

#include "Commands.hpp"
#include "Run.hpp"
#include "Store.hpp"

// May a run on another day fill the last Saturday, when nobody ran then? Set to false to ink Saturdays only.
constexpr bool kOtherDaysCount = true;

class Service
{
public:
    explicit Service(SDK::Kernel &kernel) : mKernel(kernel) {}

    void run();

private:
    enum Cue : uint8_t { CUE_READY, CUE_NO_FIX, CUE_GO, CUE_SPLIT, CUE_LOST, CUE_DONE, CUE_COUNT };
    using Stage = Five::Stage;

    void start();                 // reads the files
    void readConfig();
    void writeConfig();

    void onDo(const CustomMessage::Do &m, uint32_t now);
    void onFix(const SDK::Message::Sensor::EventData &event, uint32_t now);
    void onTime(uint32_t now);
    uint32_t waitMs(uint32_t now) const;

    void go(Stage stage, uint32_t now);
    void recognise(Five::Geo at);
    void assumeLast();            // no position: the course is probably the one of the last run
    void setCourse(Five::Course *course);
    void setRows();
    void begin(uint32_t now);
    void finish(bool full, uint32_t now);
    void saveGoing(uint32_t now);
    void resume(uint32_t now);    // the run from before a restart, if there is one
    void keep();                  // the run as a file of its own, not inked
    bool addKept(const Five::Splits &splits, const Five::Track &track, int32_t day);
    void ink();
    bool canInk(int32_t day);
    Five::Course *settleCourse();
    Five::Course &newCourse();
    const Five::Splits *rival() const;
    void end(uint32_t now);       // back to the year

    void play(Cue cue);
    void light(uint32_t ms);
    void snapshot();

    SDK::Kernel &mKernel;
    SDK::Sensor::Connection mGps{SDK::Sensor::Type::GPS_LOCATION, 1000, 0};

    Five::State   mState;
    Five::Courses mCourses;
    Five::Year    mYear;          // of the day in mPending or of today
    Five::Pending mPending;
    Five::TrackFile mLastTrack;   // of the course in use
    Five::Run     mRun;
    Five::Splits  mTarget;

    Stage    mStage = Stage::IDLE;
    uint32_t mSince = 0;          // when this stage began
    uint32_t mSearch = 0;         // when the search began
    uint32_t mRunStart = 0;
    uint32_t mSaved = 0;          // when the run on its way was last saved
    int32_t  mRunDay = 0;
    uint32_t mTold = 0;           // the last snapshot in a stage with a clock
    Five::Course *mCourse = nullptr;
    Five::Geo mHere;
    uint32_t mHereAt = 0;
    bool     mHasPlace = false;   // the run began with a position
    uint8_t  mGoodFixes = 0;
    uint8_t  mSplit = 0;
    Five::Rival mRows[3] = {};
    uint8_t  mRowCount = 0, mRow = 0;
    bool     mResumed = false;    // the finished run is from before a restart
    uint16_t mFiles = 0, mInked = 0, mKept = 0;

    bool     mGui = false;
    bool     mUnsent = false;     // the GUI missed the last snapshot
};

#endif // SERVICE_HPP
