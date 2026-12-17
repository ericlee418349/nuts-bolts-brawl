#pragma once

#include <array>

#include "event/event_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

// What a seat's parts did in the current contest, for the design note on the results card.
// Slots are PartType values; the last slot is the core (a body slam).
inline constexpr u32 kPartSlots = kPartTypeCount + 1;
inline constexpr u8 kCoreSlot = static_cast<u8>(kPartSlots - 1);

struct PartTally {
    std::array<u8, kPartSlots> hits{};               // separate hard hits landed on rivals (see kNoteHitGap)
    std::array<u8, kPartSlots> knockouts{};          // rivals that fell after this part hit them
    u8 picks = 0;                                    // loose parts picked up and attached
    u8 breaks = 0;                                   // own parts lost
    std::array<u32, kMaxContestants> lastHitTicks{}; // by victim: recorded tick + 1 of the last Hit, 0 = none
    // Races: metres of forward progress made while each driving part was working (the core
    // slot: while none was). Every driving part that was on that tick gets the metres.
    std::array<f32, kPartSlots> carried{};
    f32 lastX = 0.0f;      // the core's x last tick
    ecs::Entity lastRig{}; // the rig lastX belongs to (a respawn starts a new one)
};

// A step longer than this in one tick is a respawn or a teleport, not driving.
inline constexpr f32 kNoteMaxCarryStep = 1.0f;
// Contact keeps sending Hit events (every kHitRepeatTicks), so a hit only counts after this
// long without one on the same rival: a paddle leaning on someone is one hit, not fifty.
inline constexpr f32 kNoteHitGap = 0.5f;

// One line of design feedback (spec 1.7: building should visibly pay off). Picked from the
// tally in order: knockouts, a long flight on a flying part, hits with a striking part (glove,
// paddle, spinner, piston), what carried the rig in a race (a part other than wheels first),
// pick-ups, parts lost.
enum class NoteType : u8 { None, Knockouts, Hits, Flight, Carried, Picks, Battered };

struct DesignNote {
    NoteType type = NoteType::None;
    u8 slot = 0; // PartType value, or kCoreSlot
    u8 count = 0;
    f32 seconds = 0.0f; // Flight: the longest flight
    f32 metres = 0.0f;  // Carried: forward progress made with that part working
};

inline constexpr u8 kNoteMinHits = 3;
inline constexpr f32 kNoteMinFlight = 2.0f;
inline constexpr u8 kNoteMinBreaks = 3;
inline constexpr f32 kNoteMinCarry = 15.0f;

DesignNote createDesignNote(const PartTally& tally, const Contestant& c);

// Tally slot of a Hit's or Fall's part, or kPartSlots when it is not a part (a ghost trap).
u32 getTallySlot(u8 part);

} // namespace nuts_bolts::game
