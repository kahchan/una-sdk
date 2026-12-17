#ifndef SERVICE_HPP
#define SERVICE_HPP

#include "Day.hpp"
#include "SDK/Messages/CommandMessages.hpp"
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
        , mStepSensor(SDK::Sensor::Type::STEP_COUNTER) {}

    void run();

private:
    struct Now { uint32_t sec; uint8_t weekday; uint32_t day; };

    Now  now();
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
    intermezzo::Engine      mEngine;
    intermezzo::Activity    mActivity = intermezzo::Activity::Unknown;
    bool                    mGuiUp = false;
    uint8_t                 mLook = 0, mWeekday = 0;
    uint32_t                mSec = 0, mDay = 0, mPushedAt = 0, mCell = 0;
    uint32_t                mStepBase = 0, mBurstSteps = 0;
    bool                    mHaveStepBase = false;
#ifdef INTERMEZZO_SIM
    uint32_t                mWalkFrom = 0, mWalkUntil = 0;   // the simulated person complies with a prompt
#endif
};

#endif // SERVICE_HPP
