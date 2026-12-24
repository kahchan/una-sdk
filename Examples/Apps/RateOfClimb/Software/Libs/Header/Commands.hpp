#ifndef COMMANDS_HPP
#define COMMANDS_HPP

#include "SDK/Messages/MessageBase.hpp"
#include "SDK/Messages/MessageTypes.hpp"

#include <cstdint>

namespace Roc {

enum class Act : uint8_t {
    REFRESH,
    STARTED,     // the first-open screen was read
    POSTER,      // value: the number of posters seen
    LAP,         // on to the next lap
    TOGGLE,      // day, value: the row, minute: its time
    LIGHT,       // value: seconds
};

} // namespace Roc

#pragma pack(push, 4)

namespace CustomMessage {

constexpr SDK::MessageType::Type SNAPSHOT = 0x00000001;   // Service --> GUI
constexpr SDK::MessageType::Type DO       = 0x00000010;   // GUI --> Service

struct Snapshot : public SDK::MessageBase {
    enum Flag : uint8_t { READY = 1, HOLD = 2, RISING = 4, LIFT = 8, NO_SENSOR = 16 };

    uint16_t files = 0;           // goes up with each change of the log
    uint8_t  flags = 0;
    uint8_t  spare = 0;
    int32_t  today = 0;
    float    rate = 0;            // metres a minute
    float    gain = 0;            // metres of the climb so far
    float    counted = 0;         // ... the part that is in the log

    Snapshot() : SDK::MessageBase(SNAPSHOT) {}
};

struct Do : public SDK::MessageBase {
    Roc::Act act = Roc::Act::REFRESH;
    uint8_t  value = 0;
    uint16_t minute = 0;
    int32_t  day = 0;

    Do() : SDK::MessageBase(DO) {}
};

} // namespace CustomMessage

#pragma pack(pop)

// The kernel drops anything over 256 bytes silently.
static_assert(sizeof(CustomMessage::Snapshot) <= 256 && sizeof(CustomMessage::Do) <= 256, "message pool limit");

#endif // COMMANDS_HPP
