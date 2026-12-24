#ifndef SERVICE_HPP
#define SERVICE_HPP

#include "Day.hpp"
#include "SDK/Messages/CommandMessages.hpp"
#include "SDK/Messages/SensorLayerMessages.hpp"
#include "SDK/Kernel/Kernel.hpp"
#include "SDK/SensorLayer/SensorConnection.hpp"

#include <cstddef>
#include <cstdint>

class Service
{
public:
    explicit Service(SDK::Kernel &kernel)
        : mKernel(kernel)
        , mActivitySensor(SDK::Sensor::Type::ACTIVITY_RECOGNITION)
        , mStepSensor(SDK::Sensor::Type::STEP_COUNTER)
        , mTouchSensor(SDK::Sensor::Type::TOUCH_DETECT)
        , mAccelSensor(SDK::Sensor::Type::ACCELEROMETER, 40, 200) {}   // ms: 25 Hz, in batches that fit a message

    void run();

private:
    struct Now { uint32_t sec; uint8_t weekday; uint32_t day; };

    Now  now();
    uint32_t nowMs();
    intermezzo::Activity activity(uint32_t ms) const;
    void tick(const Now &n, uint32_t ms);
    void connectSensors(uint32_t ms);
    void onSensor(const SDK::Message::Sensor::EventData &event);
    void onEvents(uint8_t ev);
    template <size_t N>
    void vibro(const char *what, const SDK::Message::RequestVibroPlay::Note (&notes)[N]);
    bool readSaved(const char *path, void *out, size_t len);
    void requestGui();
    void push();
    void save();
    void load();
    void saveLook();
    void saveWindow();
    bool writeAtomic(const char *tmp, const char *dst, const void *data, size_t len);

    SDK::Kernel            &mKernel;
    SDK::Sensor::Connection mActivitySensor;
    SDK::Sensor::Connection mStepSensor;
    SDK::Sensor::Connection mTouchSensor;
    SDK::Sensor::Connection mAccelSensor;   // connected only in a break
    intermezzo::Motion      mMotion;
    intermezzo::Engine      mEngine;
    intermezzo::Activity    mActivity = intermezzo::Activity::Unknown, mTicked = intermezzo::Activity::NoData;
    bool                    mSeen = false;   // a movement sensor has reported
    bool                    mWorn = true;    // until the touch sensor says otherwise
    bool                    mGuiUp = false;
    uint8_t                 mLook = 0, mWeekday = 0;
    uint32_t                mSec = 0, mDay = 0, mPushedAt = 0, mCell = 0;
    uint32_t                mTickMs = 0, mConnectMs = 0, mAccelMs = 0, mActivityMs = 0, mStepMs = 0;   // monotonic; mStepMs 0 = no step seen yet
    uint32_t                mStepCount = 0, mSteps = 0, mBurstSteps = 0;   // the counter, new since the last tick, in this break
    bool                    mHaveSteps = false;
#ifdef INTERMEZZO_SIM
    uint32_t                mWalkFrom = 0, mWalkUntil = 0;   // the simulated person complies with a prompt
#endif
};

#endif // SERVICE_HPP
