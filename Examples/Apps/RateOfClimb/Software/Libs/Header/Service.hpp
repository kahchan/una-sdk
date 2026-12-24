#ifndef SERVICE_HPP
#define SERVICE_HPP

#include "SDK/Kernel/Kernel.hpp"
#include "SDK/Messages/SensorLayerMessages.hpp"
#include "SDK/SensorLayer/SensorConnection.hpp"

#include "Climb.hpp"
#include "Commands.hpp"
#include "Log.hpp"

// Runs from boot (APP_AUTOSTART) until the watch stops it, with or without the GUI.
class Service
{
public:
    explicit Service(SDK::Kernel &kernel) : mKernel(kernel) {}

    void run();

private:
    void listen(uint32_t now);                 // connects the sensors at the rate that is needed now
    void deaf();
    void onData(const SDK::Message::Sensor::EventData &event, uint32_t now);
    void onDo(const CustomMessage::Do &m);
    void count(uint32_t now);                  // what the climb has gained
    void changed(bool peak);
    void celebrate();
    void save(uint32_t now);
    void light(uint32_t ms);
    void snapshot();
    int32_t today();
    uint32_t latency() const;

    SDK::Kernel &mKernel;
    SDK::Sensor::Connection mPressure{SDK::Sensor::Type::PRESSURE};
    SDK::Sensor::Connection mSteps{SDK::Sensor::Type::STEP_COUNTER};
    Roc::Climb mClimb;
    Roc::Log   mLog;
    bool     mGui = false;
    bool     mFast = false;        // the sensors run at the rate for the open app
    bool     mDirty = false;       // the log is newer than its file
    bool     mUnsent = false;
    uint32_t mSavedAt = 0;
    uint32_t mTriedAt = 0;         // to connect
    uint32_t mDeafSince = 0;
    uint16_t mFiles = 0;
};

#endif // SERVICE_HPP
