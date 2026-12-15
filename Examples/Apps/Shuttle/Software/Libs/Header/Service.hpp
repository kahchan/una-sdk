#ifndef SERVICE_HPP
#define SERVICE_HPP

#include "SDK/Kernel/Kernel.hpp"
#include "SDK/Messages/CommandMessages.hpp"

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
    void backlight(bool hold);
    void loadHistory();
    void saveHistory();

    SDK::Kernel   &mKernel;
    Shuttle::Test  mTest;
    Shuttle::History mHistory;
    bool           mSaved = false;   // this DONE is already in the history
    bool           mGui = false;
    bool           mBacklightHeld = false;
};

#endif // SERVICE_HPP
