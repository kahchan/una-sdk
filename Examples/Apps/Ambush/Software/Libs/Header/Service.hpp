#ifndef SERVICE_HPP
#define SERVICE_HPP

#include "SDK/Kernel/Kernel.hpp"
#include "SDK/Messages/CommandMessages.hpp"
#include "SDK/Messages/SensorLayerMessages.hpp"
#include "SDK/SensorLayer/SensorConnection.hpp"

#include "Score.hpp"
#include "Session.hpp"

class Service
{
public:
    explicit Service(SDK::Kernel &kernel) : mKernel(kernel) {}

    void run();

private:
    enum Cue : uint8_t { CUE_GO, CUE_EASE, CUE_COOLDOWN, CUE_RING, CUE_PAUSE, CUE_WIND, CUE_COUNT };

    void drain();
    void onPaused();
    void onDone();
    void start(uint16_t minutes, uint32_t now);
    void finish();
    void play(Cue cue);
    void connectHr();
    void onHr(const SDK::Message::Sensor::EventData &event);
    void light();
    void snapshot();
    bool load(const char *path, uint8_t &value);
    void save(const char *path, uint8_t value);

    SDK::Kernel    &mKernel;
    Ambush::Session mSession;
    uint16_t        mMinutes = Ambush::kLengths[Ambush::kDefaultLength];   // the length last used
    Ambush::Score   mScore;
    SDK::Sensor::Connection mHr{SDK::Sensor::Type::HEART_RATE};
    uint32_t        mTargetBpm = 0;     // 0: the watch has not given a maximum heart rate, so nothing is judged
    bool            mGui = false;
    bool            mUnsent = false;    // the GUI missed the last snapshot
    bool            mFresh = false;     // the first-open screen was never read
    uint32_t        mEndedAt = 0;
    uint32_t        mRings = 0;         // of the bell, still to come
    uint32_t        mPausedAt = 0;
    uint32_t        mReminders = 0;     // given in this pause
};

#endif // SERVICE_HPP
