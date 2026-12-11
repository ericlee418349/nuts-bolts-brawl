#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "blueprint/blueprint.hpp"
#include "core/math.hpp"
#include "ecs/entity.hpp"
#include "ecs/scheduler.hpp"
#include "event/event_components.hpp"
#include "sandbox/arena.hpp"
#include "tuning/tuning.hpp"

namespace prosthetic::game {

// The three events of the prototype (spec 1.6): race over a bridge of hazards, last rig
// standing on a shrinking ring, low-gravity football with a crown ball.
//
// An event is an Arena plus event components. Each event's rules are a table of function
// pointers (EventRules) looked up by EventId: the one deliberate use of polymorphism in the
// project (spec 2.6), because every event's logic is different in kind. All event state is
// components, so the rules are free functions over the arena World like every other system.

struct SpawnPoint {
    f32 x;
    f32 groundY;
};

struct EventRules {
    const char* name;
    const char* intro;
    void (*build)(Arena& arena, const Tuning& t, u64 seed);
    SpawnPoint (*spawnPoint)(ecs::World& w, u8 player);
    SpawnPoint (*respawnPoint)(ecs::World& w, const Contestant& c);
    // Rules phase, every tick (also during the countdown; check EventClock::started).
    void (*tick)(ecs::World& w, const ecs::TickContext& ctx);
    // A fall while the event runs. Returns true to respawn, false when the player is out.
    bool (*onFall)(ecs::World& w, Contestant& c, u8 attacker);
    bool (*isOver)(ecs::World& w);
    // Ranking order: true if a places before b. Ties keep player order.
    bool (*before)(const Contestant& a, const Contestant& b);
    // HUD line for a contestant, e.g. "LIVES 2  KO 1".
    void (*describe)(const Contestant& c, char* out, std::size_t size);
};

const EventRules& eventRules(EventId id);

struct EventSetup {
    EventId id = EventId::Bridge;
    u32 players = 4;
    std::array<Blueprint, kMaxContestants> designs{};
    u64 seed = 1;
};

// Builds the event: arena, layout, hazards, contestants and their rigs at the spawn points.
std::unique_ptr<Arena> createEventArena(const Tuning& tuning, const EventSetup& setup);

// Starts the event clock (end of the countdown).
void startEvent(Arena& arena);
bool eventOver(Arena& arena);

struct Ranking {
    std::array<u8, kMaxContestants> order{}; // players, best first
    u32 count = 0;
};
Ranking rankEvent(Arena& arena);

// nullptr if the player does not take part.
Contestant* findContestant(ecs::World& w, u8 player);
EventClock& eventClock(ecs::World& w);

// PreSim: moves the kinematic hazards to where they are next tick.
void hazardMotionSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules: the event's tick, then current designs follow the rigs.
void eventRulesSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules: falls (with knockout credit), elimination and respawns.
void eventLifeSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules, last: advances the event clock.
void eventClockSystem(ecs::World& w, const ecs::TickContext& ctx);

} // namespace prosthetic::game
