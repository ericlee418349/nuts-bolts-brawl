#pragma once

#include <array>
#include <optional>

#include "Contest/ContestComponents.hpp"
#include "Rig/RigComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

// What a seat's parts did in the current contest, for the design note on the results card.
// Slots are PartType values; the last slot is the core (a body slam).
inline constexpr u32 PART_SLOTS = PART_TYPE_COUNT + 1;
inline constexpr u8 CORE_SLOT = static_cast<u8>(PART_SLOTS - 1);

struct PartTally {
    std::array<u8, PART_SLOTS> hits{};               // separate hard hits landed on rivals (see NOTE_HIT_GAP)
    std::array<u8, PART_SLOTS> knockouts{};          // rivals that fell after this part hit them
    u8 picks = 0;                                    // loose parts picked up and attached
    u8 breaks = 0;                                   // own parts lost
    std::array<u32, MAX_CONTESTANTS> lastHitTicks{}; // by victim: recorded tick + 1 of the last hit, 0 = none
    // Races: metres of forward progress made while each driving part was working (the core
    // slot: while none was). Every driving part that was on that tick gets the metres.
    std::array<f32, PART_SLOTS> carried{};
    f32 lastX = 0.0f;      // the core's x last tick
    ecs::Entity lastRig{}; // the rig lastX belongs to (a respawn starts a new one)
};

// A step longer than this in one tick is a respawn or a teleport, not driving.
inline constexpr f32 NOTE_MAX_CARRY_STEP = 1.0f;
// Contact keeps sending RigHitEvents (every HIT_REPEAT_TICKS), so a hit only counts after this
// long without one on the same rival: a paddle leaning on someone is one hit, not fifty.
inline constexpr f32 NOTE_HIT_GAP = 0.5f;

// One line of design feedback (spec 1.7: building should visibly pay off). Picked from the
// tally in order: knockouts, a long flight on a flying part, hits with a striking part (glove,
// paddle, spinner, piston), what carried the rig in a race (a part other than wheels first),
// pick-ups, parts lost.
enum class NoteType : u8 { None, Knockouts, Hits, Flight, Carried, Picks, Battered };

struct DesignNote {
    NoteType type = NoteType::None;
    u8 slot = 0; // PartType value, or CORE_SLOT
    u8 count = 0;
    f32 seconds = 0.0f; // Flight: the longest flight
    f32 metres = 0.0f;  // Carried: forward progress made with that part working
};

inline constexpr u8 NOTE_MIN_HITS = 3;
inline constexpr f32 NOTE_MIN_FLIGHT = 2.0f;
inline constexpr u8 NOTE_MIN_BREAKS = 3;
inline constexpr f32 NOTE_MIN_CARRY = 15.0f;

DesignNote CreateDesignNote(const PartTally& tally, const Contestant& c);

// The tally slot of what hit a rig, or nothing when it is no part of the design (a ghost's trap).
std::optional<u8> GetTallySlot(const HitWeapon& weapon);

} // namespace nuts_bolts::game
