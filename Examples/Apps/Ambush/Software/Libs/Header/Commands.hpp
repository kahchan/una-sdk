#ifndef COMMANDS_HPP
#define COMMANDS_HPP

#include "SDK/Messages/MessageBase.hpp"
#include "SDK/Messages/MessageTypes.hpp"

#include <cstdint>

#include "Score.hpp"

#pragma pack(push, 4)

namespace CustomMessage {

// Service --> GUI
constexpr SDK::MessageType::Type SNAPSHOT = 0x00000001;

// GUI --> Service
constexpr SDK::MessageType::Type START    = 0x00000010;
constexpr SDK::MessageType::Type PAUSE    = 0x00000011;
constexpr SDK::MessageType::Type RESUME   = 0x00000012;
constexpr SDK::MessageType::Type FINISH   = 0x00000013;
constexpr SDK::MessageType::Type RESET    = 0x00000014;
constexpr SDK::MessageType::Type REFRESH  = 0x00000015;
constexpr SDK::MessageType::Type WIND     = 0x00000016;   // one step of the length: give the click
constexpr SDK::MessageType::Type LEARNT   = 0x00000017;   // the first-open screen was read

/// The whole session state. The GUI rebuilds the same Plan from minutes and seed, and adds its own time since receipt to
/// elapsedMs, so the two share no clock.
struct Snapshot : public SDK::MessageBase {
    uint8_t  state;       // Ambush::Session::State
    uint16_t minutes;
    uint32_t seed;
    uint32_t elapsedMs;
    uint8_t  judged;      // bursts with enough heart rate readings to judge
    uint8_t  missed[Ambush::Score::kBytes];   // a bit for each burst
    uint8_t  fresh;       // 1: the first-open screen was never read

    Snapshot() : SDK::MessageBase(SNAPSHOT), state(0), minutes(0), seed(0), elapsedMs(0), judged(0), missed(), fresh(0) {}
};

struct Start : public SDK::MessageBase {
    uint16_t minutes;

    Start() : SDK::MessageBase(START), minutes(0) {}
};

struct Pause   : public SDK::MessageBase { Pause()   : SDK::MessageBase(PAUSE) {} };
struct Resume  : public SDK::MessageBase { Resume()  : SDK::MessageBase(RESUME) {} };
struct Finish  : public SDK::MessageBase { Finish()  : SDK::MessageBase(FINISH) {} };
struct Reset   : public SDK::MessageBase { Reset()   : SDK::MessageBase(RESET) {} };
struct Refresh : public SDK::MessageBase { Refresh() : SDK::MessageBase(REFRESH) {} };
struct Wind    : public SDK::MessageBase { Wind()    : SDK::MessageBase(WIND) {} };
struct Learnt  : public SDK::MessageBase { Learnt()  : SDK::MessageBase(LEARNT) {} };

} // namespace CustomMessage

#pragma pack(pop)

// The kernel drops anything over 256 bytes silently.
static_assert(sizeof(CustomMessage::Snapshot) <= 256, "message pool limit");

#endif // COMMANDS_HPP
