#ifndef COMMANDS_HPP
#define COMMANDS_HPP

#include "SDK/Messages/MessageBase.hpp"
#include "SDK/Messages/MessageTypes.hpp"

#include <cstdint>

#include "History.hpp"

#pragma pack(push, 4)

namespace CustomMessage {

// Service --> GUI
constexpr SDK::MessageType::Type SNAPSHOT = 0x00000001;
constexpr SDK::MessageType::Type HISTORY  = 0x00000002;

// GUI --> Service
constexpr SDK::MessageType::Type START    = 0x00000010;
constexpr SDK::MessageType::Type MISS     = 0x00000011;
constexpr SDK::MessageType::Type STOP     = 0x00000012;
constexpr SDK::MessageType::Type REFRESH  = 0x00000013;
constexpr SDK::MessageType::Type RESET    = 0x00000014;
constexpr SDK::MessageType::Type HISTORY_REQ = 0x00000015;
constexpr SDK::MessageType::Type SUSPEND  = 0x00000016;   // off screen; every other message means on screen again

/// The whole test state; the GUI keeps no logic of its own. The shuttle times are relative to the
/// service's clock at send time, so the GUI adds its own receipt time and shares no clock.
struct Snapshot : public SDK::MessageBase {
    uint8_t  state;          // Shuttle::Test::State
    uint8_t  count;
    uint8_t  level;
    uint8_t  shuttle;
    uint8_t  shuttlesInLevel;
    uint8_t  warning;
    uint8_t  scoreLevel;
    uint8_t  scoreShuttle;
    uint16_t distance;       // metres
    int16_t  vo2Tenths;
    uint8_t  peakHr;         // 0 = no reading
    int32_t  startInMs;      // current shuttle start, from send time (negative once begun)
    int32_t  endInMs;        // current shuttle end, from send time

    Snapshot() : SDK::MessageBase(SNAPSHOT), state(0), count(0), level(0), shuttle(0), shuttlesInLevel(0),
                 warning(0), scoreLevel(0), scoreShuttle(0), distance(0), vo2Tenths(0), peakHr(0), startInMs(0), endInMs(0) {}
};

/// Sent when the GUI asks for it (History opens), newest first.
struct HistoryList : public SDK::MessageBase {
    uint8_t count;
    Shuttle::Result results[Shuttle::kHistoryMax];

    HistoryList() : SDK::MessageBase(HISTORY), count(0), results() {}
};

struct Start   : public SDK::MessageBase { Start()   : SDK::MessageBase(START) {} };
struct Miss    : public SDK::MessageBase { Miss()    : SDK::MessageBase(MISS) {} };
struct Stop    : public SDK::MessageBase { Stop()    : SDK::MessageBase(STOP) {} };
struct Refresh : public SDK::MessageBase { Refresh() : SDK::MessageBase(REFRESH) {} };
struct Reset   : public SDK::MessageBase { Reset()   : SDK::MessageBase(RESET) {} };
struct HistoryReq : public SDK::MessageBase { HistoryReq() : SDK::MessageBase(HISTORY_REQ) {} };
struct Suspend : public SDK::MessageBase { Suspend() : SDK::MessageBase(SUSPEND) {} };

} // namespace CustomMessage

#pragma pack(pop)

// The kernel drops anything over 256 bytes silently.
static_assert(sizeof(CustomMessage::Snapshot) <= 256, "message pool limit");
static_assert(sizeof(CustomMessage::HistoryList) <= 256, "message pool limit");

#endif // COMMANDS_HPP
