#ifndef SERVICE_HPP
#define SERVICE_HPP

#include "SDK/Kernel/Kernel.hpp"
#include "SDK/Messages/CommandMessages.hpp"
#include "SDK/SensorLayer/SensorConnection.hpp"

#include "History.hpp"
#include "Test.hpp"

class Service
{
public:
    explicit Service(SDK::Kernel &kernel) : mKernel(kernel) {}

    void run();

private:
    using Note = SDK::Message::RequestBuzzerPlay::Note;

    void drain();
    void snapshot();
    void buzz(const Note *notes, uint8_t count);
    void vibro(SDK::Message::RequestVibroPlay::Effect effect);
    void endSounds();
    void endTest();
    bool lightWanted() const { return mTest.active() && !mSuspended; }
    void light();
    void connectHr();
    void retryHr();
    void loadHistory();
    void saveHistory();

    SDK::Kernel   &mKernel;
    Shuttle::Test  mTest;
    Shuttle::History mHistory;
    SDK::Sensor::Connection mHr{SDK::Sensor::Type::HEART_RATE};
    uint8_t        mPeakHr = 0;      // highest valid bpm this test; 0 = no reading
    bool           mSaved = false;   // this DONE is already in the history
    bool           mGui = false;
    bool           mBacklightHeld = false;
    bool           mUnsent = false;  // the GUI missed the last snapshot
    bool           mSuspended = false;
    uint32_t       mSuspendedAt = 0;
    Shuttle::Test  mAtSuspend;       // the test as the runner last saw it
    bool           mHrUsed = false;  // connect() was called, so the sensor may be on even if it reported a failure
    uint32_t       mHrTriedAt = 0;
};

#endif // SERVICE_HPP
