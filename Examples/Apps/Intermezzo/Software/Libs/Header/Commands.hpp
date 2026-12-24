#ifndef COMMANDS_HPP
#define COMMANDS_HPP

#include "SDK/Messages/MessageBase.hpp"
#include "SDK/Messages/MessageTypes.hpp"

#include <cstdint>

#pragma pack(push, 4)

namespace CustomMessage {

// Service --> GUI
constexpr SDK::MessageType::Type SNAPSHOT = 0x00000001;

// GUI --> Service: bare messages, no payload
constexpr SDK::MessageType::Type GO        = 0x00000010;
constexpr SDK::MessageType::Type LATER     = 0x00000011;
constexpr SDK::MessageType::Type SWAP_LOOK = 0x00000012;
constexpr SDK::MessageType::Type REFRESH   = 0x00000014;   // back on screen: push a snapshot
constexpr SDK::MessageType::Type SET_WINDOW = 0x00000013;   // GUI --> Service: SetWindow

enum Flags : uint8_t { F_PROMPT = 1, F_SNOOZED = 2, F_BURST = 4, F_NODATA = 8 };

struct Day {
    uint8_t  log[36];   // 144 cells, 2 bits each (Engine::log)
    uint32_t sec;       // seconds of day
    uint16_t sitMin, longestMin, breaks, prompts, taken, steps;
    uint8_t  flags, filled, look, weekday;   // filled only counts with F_BURST; weekday 0 = Mon
    uint8_t  winFrom, winTo, everyDay;       // the prompt window, in quarter-hours
};

struct Snapshot : public SDK::MessageBase {
    Day d;

    Snapshot() : SDK::MessageBase(SNAPSHOT), d {} {}
};

struct SetWindow : public SDK::MessageBase {
    uint8_t from, to, everyDay;

    SetWindow() : SDK::MessageBase(SET_WINDOW), from {}, to {}, everyDay {} {}
};

} // namespace CustomMessage

#pragma pack(pop)

// The kernel drops anything over 256 bytes silently; the payload budget is 224.
static_assert(sizeof(CustomMessage::Snapshot) <= 224, "message pool limit");

#endif // COMMANDS_HPP
