#pragma once

#include <array>

#include "blueprint/blueprint.hpp"
#include "core/math.hpp"
#include "core/rng.hpp"
#include "core/types.hpp"
#include "ecs/entity.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Components of the events (see event/events.hpp). Every arena registers them (with the rest of
// the simulation components) so component ids never depend on which arena was made first.

void registerEventComponents(ecs::World& w);

enum class EventId : u8 { Bridge, Ring, Heist, Sumo, Hill, Count };
inline constexpr u32 kEventCount = static_cast<u32>(EventId::Count);

// A rule twist rolled per event (spec 1.6). Part of EventSetup, so replays keep it. Each one only
// overrides numbers (gravity, ground friction) or adds one system (wind), so it adds a value here,
// a name and a key, and a line where it takes effect.
enum class Mutator : u8 { None, LowGravity, Ice, Wind, Count };
inline constexpr u32 kMutatorCount = static_cast<u32>(Mutator::Count);
inline constexpr std::array<const char*, kMutatorCount> kMutatorNames{"", "LOW GRAVITY", "ICE",
                                                                      "STRONG WIND"};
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
    u8 slot;            // start position, a seeded shuffle of the seats (never the seat itself)
    u8 lives;           // ring
    u8 checkpoint;      // bridge
    u8 finished;        // bridge
    u8 finishPlace;     // bridge, 1-based
    u8 eliminated;      // ring
    u8 eliminatedOrder; // ring, 1 = first out
    f32 edgeRoom;       // sumo: metres from the rig to the nearer edge (ranks those still in at time up)
    f32 holdTime;       // heist: seconds as the crown's last toucher (ranks level goals)
    f32 airborne;       // seconds since the rig last touched anything
    f32 longestAir;     // longest flight that ended in a landing (for the awards)
    u16 knockouts;      // any event: rivals that fell soon after this rig hit them (for the awards)
};

// Singleton: the event's clock. time counts from the end of the countdown and keeps running
// through the outro (hazards keep moving); ended is set by the simulation itself when the time
// is up or the rules say so, so a replay ends on the same tick as the match did.
struct EventClock {
    EventId id;
    u8 started;
    u8 ended;
    u8 finishCount;
    f32 time;
    f32 firstFinishTime; // < 0 until someone finishes
    f32 killY;
    u8 eliminations;
    Mutator mutator;
};

// Scores, falls, eliminations, ghosts and flights only count while the event is live: not
// during the countdown, and not during the outro after it ended.
constexpr bool eventLive(const EventClock& c) {
    return c.started != 0 && c.ended == 0;
}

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

// Ghost mischief (spec 1.6): a player without a rig (waiting to respawn, or out) flies over
// the arena and drops a hazard every ghosts.dropCooldown seconds. Not a physics body.
enum class HazardKind : u8 { Banana, Spring, Count };
inline constexpr u32 kMaxHazards = 6; // the oldest goes when another is dropped
struct Ghost {
    Vec2 pos;
    f32 cooldown;
    u16 drops;
    u8 player;
    HazardKind next;
};
// A dropped hazard: a small dynamic body that disappears after ghosts.hazardLife seconds.
struct GhostHazard {
    f32 life;
    u8 player;
    HazardKind kind;
};

// Singleton of the ring event.
struct RingState {
    ecs::Entity platform;
    f32 half; // current platform half width
    f32 sweepAngle;
};

// Singleton of the sumo event: the ring floor, its two lips and how wide it is now.
struct SumoState {
    ecs::Entity floor;
    std::array<ecs::Entity, 2> lips; // left, right
    f32 half;
};

// Singleton of the heist event.
struct HeistState {
    ecs::Entity ball;
    Pcg32 rng;
    f32 resetTimer; // > 0: the ball waits off-field after a goal
    u8 lastTouch;   // player who last touched the ball, or kNoPlayer
};

// Hill climb: a boulder rolling down the slope, gone once it reaches the foot or grows old.
struct Boulder {
    f32 age;
};
// Singleton of the hill climb: when the next boulder rolls off the summit.
struct HillState {
    Pcg32 rng;
    f32 nextBoulder; // event clock time
};

// Layout facts shared with the view and the bots.
inline constexpr f32 kBridgeFinishX = 96.0f;
inline constexpr std::array<Vec2, 5> kBridgeCheckpoints{
    {{-4.0f, 0.0f}, {26.0f, 0.0f}, {46.0f, 0.0f}, {64.5f, 1.3f}, {84.5f, 1.3f}}};
// Gaps between bridge platforms (x ranges): hints for bots, no physics.
inline constexpr std::array<std::array<f32, 2>, 3> kBridgeGaps{
    {{22.0f, 24.5f}, {42.0f, 44.5f}, {80.0f, 82.5f}}};

// Hill climb: a flat start, then three slopes, each steeper (20, 28, 35 degrees), with a flat
// landing between them, up to a flat summit. Points are where each slope starts and ends.
inline constexpr std::array<Vec2, 6> kHillSlopes{
    {{0.0f, 0.0f}, {16.0f, 5.82f}, {20.0f, 5.82f}, {36.0f, 14.33f}, {40.0f, 14.33f}, {54.0f, 24.13f}}};
inline constexpr f32 kHillRoof = 4.0f; // clearance under the rock roof over each slope
inline constexpr f32 kHillSummitEnd = 64.0f;
inline constexpr f32 kHillFinishX = 58.0f;
inline constexpr std::array<Vec2, 3> kHillCheckpoints{{{-4.0f, 0.0f}, {18.0f, 5.82f}, {38.0f, 14.33f}}};

// A race (the bridge, the hill): first past finishX wins, the rest by how far they got;
// falling off sends a rig back to its last checkpoint.
struct RaceCourse {
    const Vec2* checkpoints;
    u32 count;
    f32 finishX;
    f32 finishY; // the ground at the finish line
};
constexpr bool isRace(EventId id) {
    return id == EventId::Bridge || id == EventId::Hill;
}
constexpr RaceCourse raceCourse(EventId id) {
    if (id == EventId::Hill) {
        return RaceCourse{kHillCheckpoints.data(), static_cast<u32>(kHillCheckpoints.size()), kHillFinishX,
                          kHillSlopes.back().y};
    }
    return RaceCourse{kBridgeCheckpoints.data(), static_cast<u32>(kBridgeCheckpoints.size()), kBridgeFinishX,
                      1.3f};
}

// What an event is made from: everything a replay needs besides the tuning and the inputs.
struct EventSetup {
    EventId id = EventId::Bridge;
    u32 players = 4;
    std::array<Blueprint, kMaxContestants> designs{};
    u64 seed = 1;
    Mutator mutator = Mutator::None;
};

} // namespace nuts_bolts::game
