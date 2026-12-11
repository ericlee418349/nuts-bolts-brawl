#pragma once

#include <array>
#include <cstddef>
#include <memory>

#include "blueprint/blueprint.hpp"
#include "core/math.hpp"
#include "core/rng.hpp"
#include "ecs/entity.hpp"
#include "ecs/scheduler.hpp"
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

enum class EventId : u8 { Bridge, Ring, Heist, Count };
inline constexpr u32 kEventCount = static_cast<u32>(EventId::Count);
inline constexpr u32 kMaxContestants = 4;

// One per player for the whole event; outlives the rig through falls and respawns.
struct Contestant {
    Blueprint design; // current design: broken parts leave it, picked-up parts join it (spec 1.7)
    ecs::Entity rig;  // core entity; null while waiting to respawn or after elimination
    f32 respawnTimer;
    f32 progress;   // bridge: furthest x reached
    f32 finishTime; // bridge: event clock at the finish line
    u16 kos;        // ring: opponents knocked out
    u16 goals;      // heist
    u16 falls;
    u8 player;
    u8 lives;           // ring
    u8 checkpoint;      // bridge
    u8 finished;        // bridge
    u8 finishPlace;     // bridge, 1-based
    u8 eliminated;      // ring
    u8 eliminatedOrder; // ring, 1 = first out
};

// Singleton: the event's clock. time counts from the end of the countdown.
struct EventClock {
    EventId id;
    u8 started;
    u8 finishCount;
    u8 eliminations;
    f32 time;
    f32 firstFinishTime; // < 0 until someone finishes
    f32 killY;
};

// A kinematic hazard and how it moves (driven every tick by hazardMotionSystem).
enum class PathKind : u8 { Pendulum, Pusher, Sweeper };
struct KinematicPath {
    PathKind kind;
    Vec2 anchor;   // pivot (pendulum, sweeper) or centre (pusher)
    f32 amplitude; // radians (pendulum) or metres (pusher)
    f32 period;
    f32 phase;
};

// Tag: the crown ball of the heist.
struct Ball {};

// Singleton of the ring event.
struct RingState {
    ecs::Entity platform;
    f32 half; // current platform half width
    f32 sweepAngle;
};

// Singleton of the heist event.
struct HeistState {
    ecs::Entity ball;
    Pcg32 rng;
    f32 resetTimer; // > 0: the ball waits off-field after a goal
    u8 lastTouch;   // player who last touched the ball, or kNoPlayer
};

// Layout facts shared with the view and the bots.
inline constexpr f32 kBridgeFinishX = 96.0f;
inline constexpr std::array<Vec2, 5> kBridgeCheckpoints{
    {{-4.0f, 0.0f}, {26.0f, 0.0f}, {46.0f, 0.0f}, {64.5f, 1.3f}, {84.5f, 1.3f}}};
// Gaps between bridge platforms (x ranges): hints for bots, no physics.
inline constexpr std::array<std::array<f32, 2>, 3> kBridgeGaps{
    {{22.0f, 24.5f}, {42.0f, 44.5f}, {80.0f, 82.5f}}};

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
