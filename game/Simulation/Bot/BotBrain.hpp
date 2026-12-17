#pragma once

#include "Core/InputFrame.hpp"
#include "Core/Rng.hpp"
#include "Core/Types.hpp"
#include "Ecs/World.hpp"

namespace nuts_bolts::game {

// Bots play through InputFrames only, exactly like people (spec 2.6): they read the arena and
// return a frame, and can never change game state. That keeps bot matches fair and lets the
// balance tools (M4) trust what bots measure.
//
//   Masher:  random presses, a floor for "how well does anything do".
//   Sloppy:  Utility's plan seen late and fumbled: it re-thinks only every reaction time, misses
//            the action keys now and then and sometimes steers the wrong way. A stand-in for a
//            newcomer, so the skill gap compares two players, not a player and a cat on the keys.
//   Utility: steers by the contest's goal (go right, chase the nearest rival, push the crown into
//            a goal), jumps gaps, pushers and when stuck, hops the ring's sweeper, and presses
//            each part's keys when that part helps (wheels and gait while travelling, strikes
//            in reach, thrusters to climb); see UseParts in BotParts.cpp.

enum class BotType : u8 { Masher, Utility, Sloppy };

// A computer opponent's character, so the three rivals feel like people rather than one
// program three times. It tilts how a Utility bot plays, never what it can do:
//   Brute:     fights closer to the edge, swings from further away, hops at rivals more.
//   Coward:    keeps well back from the edge, swings only up close, runs off for a moment
//              after a hard hit.
//   Prankster: picks on the person (seat 0) when they are about as near as anyone, and haunts
//              them as a ghost.
// Only match bots get one; the balance tools play plain bots.
enum class Persona : u8 { None, Brute, Coward, Prankster, Count };
inline constexpr u32 PERSONA_COUNT = static_cast<u32>(Persona::Count);
// The persona a match gives the computer in a seat: 1 Brute, 2 Coward, 3 Prankster, else None.
Persona GetSeatPersona(u8 seat);

// A bot's memory between ticks. Lives in the match World, never in the arena.
struct BotBrain {
    BotType type;
    u8 player;
    u8 isReversing; // backing up to get unstuck
    Pcg32 rng;
    f32 stuckTime;  // seconds without moving the way it wants
    f32 actionTime; // seconds into the current strike pulse
    f32 moveTime;   // Masher: seconds left on the current random move; Sloppy: until it re-thinks
    InputFrame heldFrame;
    Persona persona = Persona::None;
    f32 retreatSeconds = 0.0f; // Coward: seconds left running from the last hard hit
    u64 lastHitTick = 0;       // the rig's lastHitTick when last looked at
    f32 clawSeconds = 0.0f;    // seconds the claws have been in their current state (open, empty, holding)
    u8 isClawKeyDown = 0;      // the claw key was pressed last tick (a toggle needs a fresh press)
};

BotBrain MakeBot(BotType type, u8 player, u64 seed);

// The frame the bot presses this tick in a contest arena (see Contest/ContestRules.hpp). Reads only.
InputFrame ThinkBot(ecs::World& arena, BotBrain& bot, f32 dt);

} // namespace nuts_bolts::game
