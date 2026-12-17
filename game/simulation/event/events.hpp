#pragma once

#include <cstddef>

#include "core/rng.hpp"
#include "ecs/scheduler.hpp"
#include "event/event_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

// The three events of the prototype (spec 1.6): race over a bridge of hazards, last rig
// standing on a shrinking ring, low-gravity football with a crown ball.
//
// An event is an arena World plus event components (arena/event_arena.hpp builds one). Each event's rules are
// a table of function pointers (EventRules) looked up by EventId: the one deliberate use of polymorphism in
// the project (spec 2.6), because every event's logic is different in kind. All event state is components, so
// the rules are free functions over the arena World like every other system.

struct SpawnPoint {
    f32 x;
    f32 groundY;
};

// Where rigs may stand at the start, left to right: wide designs are spread inside it so no two
// start overlapping.
struct SpawnRoom {
    f32 left;
    f32 right;
};

struct EventRules {
    const char* name;
    const char* intro;
    void (*build)(ecs::World& w, const Tuning& t, u64 seed);
    // slot: the contestant's start position (Contestant::slot), so no seat always starts in front.
    SpawnPoint (*spawnPoint)(ecs::World& w, u8 slot);
    SpawnRoom (*spawnRoom)(ecs::World& w);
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

// Seconds of play: durations.event, cut to finishRush after the first finish.
f32 eventTimeLimit(const Tuning& t, const EventClock& clock);

// The ring sweeper's angular speed (radians per second) at this many seconds into the event.
f32 sweepSpeed(const RingTuning& r, f32 time);

// Who gets credit for a ball touched by the players in touchMask (bit p = player p) this step:
// the current holder keeps a contested ball, otherwise a random toucher (never by seat number).
u8 pickToucher(u32 touchMask, u8 holder, Pcg32& rng);

// nullptr if the player does not take part.
Contestant* findContestant(ecs::World& w, u8 player);
EventClock& eventClock(ecs::World& w);

// PreSim: moves the kinematic hazards to where they are next tick.
void hazardMotionSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim: the sumo ring's lips glide in as it shrinks (pushing rigs inwards, never into them).
void sumoLipSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules: the event's tick, then current designs follow the rigs.
void eventRulesSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules: falls (with knockout credit), elimination and respawns.
void eventLifeSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules, last: advances the event clock.
void eventClockSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim, only with the wind mutator: pushes every dynamic body sideways in gusts.
void windSystem(ecs::World& w, const ecs::TickContext& ctx);

} // namespace nuts_bolts::game
