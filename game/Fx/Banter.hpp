#pragma once

#include <array>

#include "Arena/GameEvents.hpp"
#include "Bot/BotBrain.hpp"
#include "Core/Types.hpp"
#include "Ecs/World.hpp"
#include "Match/MatchFlow.hpp"

namespace nuts_bolts::game {

// Trash talk: the computers react out loud to what happens to them and to the person, each
// in its persona's voice, and hold a grudge against whoever knocked them out. Part of the FX
// World: it reads the same feeds as the sound and never touches the match.

// What a computer is reacting to.
enum class Quip : u8 {
    RoundStart,      // the countdown begins
    KnockedYou,      // it knocked the person out
    KnockedOther,    // it knocked another computer out
    KnockedOutByYou, // the person knocked it out (it remembers)
    Revenge,         // it knocked out the person who had knocked it out before
    LostPart,        // a part of its rig broke off
    Eliminated,      // it is out of the contest
    Scored,          // it scored a goal
    Finished,        // it crossed the finish line first
    Won,             // it won the contest
    YouWon,          // the person won the contest
    Respawned,       // it is back in
    Haunt,           // as a ghost it dropped something
    Count
};
inline constexpr u32 QUIP_COUNT = static_cast<u32>(Quip::Count);
inline constexpr u32 QUIP_VARIANTS = 3; // lines per persona and quip (View/Labels)

inline constexpr f32 CHATTER_SECONDS = 2.4f; // a line stays up this long
inline constexpr f32 SEAT_QUIET = 2.5f;      // a computer says nothing again for this long
inline constexpr f32 ROOM_QUIET = 1.0f;      // and nobody else starts talking for this long
inline constexpr u32 MAX_CHATTER = 3;        // lines on screen at once

// One line being said: entity per line.
struct BanterLine {
    u8 seat;
    Quip quip;
    u8 variantIndex; // which of the QUIP_VARIANTS
    f32 ageSeconds;
};

// Singleton: who may talk and who holds a grudge against the person.
struct BanterState {
    std::array<f32, MAX_CONTESTANTS> quietSeconds{}; // seconds until each seat may talk
    f32 roomQuietSeconds = 0.0f;
    std::array<u8, MAX_CONTESTANTS> grudgeCounts{}; // knockouts by a person not yet paid back
    u32 seed = 0x6a09e667u;
    u8 peopleMask = 1u << HUMAN_SEAT; // a bit per seat a person plays: computers talk, people do not
};

void RegisterBanter(ecs::World& fx);
// Reacts to one match event (from ListenToMatch).
void ReactToGameEvent(ecs::World& fx, const GameEvent& event);
// Reacts to entering a match phase.
void ReactToPhase(ecs::World& fx, MatchFlow& match, MatchPhase phase);
// Ages the lines on screen and drops finished ones.
void UpdateBanterSystem(ecs::World& fx, const ecs::TickContext& ctx);

} // namespace nuts_bolts::game
