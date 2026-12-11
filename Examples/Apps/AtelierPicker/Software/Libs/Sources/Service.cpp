#include "Service.hpp"

#include "SDK/Messages/MessageBase.hpp"
#include "SDK/Messages/MessageTypes.hpp"

namespace {
constexpr uint32_t kStartupGraceMs = 5000;
}

void Service::run()
{
    bool guiStarted = false;
    const uint32_t startTime = mKernel.sys.getTimeMs();

    while (true) {
        uint32_t wait = 60000;
        if (!guiStarted) {
            const uint32_t elapsed = mKernel.sys.getTimeMs() - startTime;
            if (elapsed >= kStartupGraceMs) {
                return;   // the GUI never came up
            }
            wait = kStartupGraceMs - elapsed;
        }

        SDK::MessageBase *msg;
        if (!mKernel.comm.getMessage(msg, wait)) {
            continue;
        }
        const SDK::MessageType::Type type = msg->getType();
        mKernel.comm.releaseMessage(msg);

        if (type == SDK::MessageType::COMMAND_APP_NOTIF_GUI_RUN) {
            guiStarted = true;
        } else if (type == SDK::MessageType::COMMAND_APP_STOP || type == SDK::MessageType::COMMAND_APP_NOTIF_GUI_STOP) {
            return;
        }
    }
}
