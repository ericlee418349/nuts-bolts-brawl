#pragma once

#include <cstddef>

#include "Contest/ContestComponents.hpp"
#include "Core/Rng.hpp"
#include "Ecs/Scheduler.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

// The contests: races over a bridge of hazards and up a hill, last rig standing on a shrinking ring
// or in a sumo ring, and low-gravity football with a crown ball. Each has its own file in
// Contest/Rules/.
//
// A contest is an arena World plus contest components (Arena/ContestArena.hpp builds one). Each contest's
// rules are a table of function pointers (ContestRules) looked up by ContestType: the one deliberate use of
// polymorphism in the project (spec 2.6), because every contest's logic is different in kind. All contest
// state is components, so the rules are free functions over the arena World like every other system.

struct SpawnPoint {
    f32 x;
    f32 groundY;
};

// Where rigs may stand at the start, left to right: wide designs are spread inside it so no two
// start overlapping.
struct SpawnRoom {
    f32 leftWall;
    f32 rightWall;
};

struct ContestRules {
    const char* name;
    const char* intro;
    void (*build)(ecs::World& w, const Tuning& t, u64 seed);
    // slot: the contestant's start position (Contestant::startSlotIndex), so no seat always starts in front.
    SpawnPoint (*spawnPoint)(ecs::World& w, u8 slot);
    SpawnRoom (*spawnRoom)(ecs::World& w);
    SpawnPoint (*respawnPoint)(ecs::World& w, const Contestant& c);
    // Rules phase, every tick (also during the countdown; check ContestClock::started).
    void (*tick)(ecs::World& w, const ecs::TickContext& ctx);
    // A fall while the contest runs. Returns true to respawn, false when the player is out.
    bool (*onFall)(ecs::World& w, Contestant& c, u8 attacker);
    bool (*isOver)(ecs::World& w);
    // Ranking order: true if a places before b. Ties keep player order.
    bool (*isAhead)(const Contestant& a, const Contestant& b);
    // HUD line for a contestant, e.g. "LIVES 2  KO 1".
    void (*describe)(const Contestant& c, char* out, std::size_t size);
};

// The rules of a contest (Contest/Rules/ContestRuleTable.hpp).
const ContestRules& GetContestRules(ContestType contest);

// Seconds of play: durations.contest, cut to finishRush after the first finish.
f32 GetContestTimeLimit(const Tuning& t, const ContestClock& clock);

// The ring sweeper's angular speed (radians per second) at this many seconds into the contest.
f32 GetSweepSpeed(const RingTuning& r, f32 time);

// Who gets credit for a ball touched by the players in touchMask (bit p = player p) this step:
// the current holder keeps a contested ball, otherwise a random toucher (never by seat number).
u8 PickToucher(u32 touchMask, u8 holder, Pcg32& rng);

// nullptr if the player does not take part.
Contestant* FindContestant(ecs::World& w, u8 player);
ContestClock& GetContestClock(ecs::World& w);

} // namespace nuts_bolts::game
