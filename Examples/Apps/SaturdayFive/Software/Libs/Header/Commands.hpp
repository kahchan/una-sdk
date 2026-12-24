#ifndef COMMANDS_HPP
#define COMMANDS_HPP

#include "SDK/Messages/MessageBase.hpp"
#include "SDK/Messages/MessageTypes.hpp"

#include <cstdint>

#include "Store.hpp"

namespace Five {

// Where a run is. Between runs (IDLE) the GUI shows the year and what belongs to it on its own.
enum class Stage : uint8_t { IDLE, SEARCH, NO_FIX, READY, RUN, STOP, ASK, SHORT, DONE };

enum class Act : uint8_t {
    REFRESH,
    BEGIN,       // look for the GPS
    OPEN, BACK, DOWN,   // a button, in the stage that the runner saw
    RIVAL,       // value: the row
    TARGET,      // value: seconds
    SEEN,        // the first-open animation is over
    ID,          // text: the runner's ID
    LIGHT,       // value: seconds; 0: until the next cue
};

} // namespace Five

#pragma pack(push, 4)

namespace CustomMessage {

constexpr SDK::MessageType::Type SNAPSHOT = 0x00000001;   // Service --> GUI
constexpr SDK::MessageType::Type DO       = 0x00000010;   // GUI --> Service

struct Snapshot : public SDK::MessageBase {
    enum Flag : uint8_t { SEEN = 1, LOST = 2, CAN_INK = 4, CAN_GO_ON = 8, HAS_PLACE = 16 };

    Five::Stage stage = Five::Stage::IDLE;
    uint8_t  flags = 0;
    uint16_t files = 0;           // goes up with each change of the saved files
    uint16_t inked = 0;           // goes up when a run was inked: show it
    uint16_t kept = 0;            // goes up when a run was kept, but not inked: show it
    Five::Slot slot = {0, 0};     // the place of today on the dial
    int32_t  today = 0;
    char     id[Five::kIdMax + 1] = {};

    char     course[Five::kNameMax + 1] = {};
    uint16_t courseNumber = Five::kNoCourse;
    uint8_t  rowCount = 0, row = 0;
    Five::Rival rows[3] = {};
    uint16_t rowSecs[3] = {};
    uint8_t  lastIsWeek = 0;      // the last run here was a week ago or less

    uint32_t stageMs = 0;         // since the start of the search; of the run from then on
    uint32_t secs = 0;            // the time that a question or the result is about
    float    metres = 0;
    float    rivalMetres = -1;    // below 0: no rival
    int16_t  gap = 0;             // seconds ahead of the rival; at the end, of its whole time
    uint8_t  split = 0;           // the last kilometre that is full
    uint16_t splitSecs = 0;
    int16_t  splitGap = 0;        // seconds quicker than the rival in it

    Snapshot() : SDK::MessageBase(SNAPSHOT) {}
};

struct Do : public SDK::MessageBase {
    Five::Act   act = Five::Act::REFRESH;
    Five::Stage stage = Five::Stage::IDLE;
    uint16_t    value = 0;
    char        text[Five::kIdMax + 1] = {};

    Do() : SDK::MessageBase(DO) {}
};

} // namespace CustomMessage

#pragma pack(pop)

// The kernel drops anything over 256 bytes silently.
static_assert(sizeof(CustomMessage::Snapshot) <= 256 && sizeof(CustomMessage::Do) <= 256, "message pool limit");

#endif // COMMANDS_HPP
