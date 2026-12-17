#pragma once

#include <array>

#include "Blueprint/Blueprint.hpp"
#include "Core/Math.hpp"
#include "Core/Rng.hpp"
#include "Core/Types.hpp"
#include "Ecs/Entity.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Components of the contests (see Contest/ContestRules.hpp). Every arena registers them (with the rest of
// the simulation components) so component ids never depend on which arena was made first.

void RegisterContestComponents(ecs::World& w);

enum class ContestType : u8 { Bridge, Ring, Heist, Sumo, Hill, Count };
inline constexpr u32 CONTEST_COUNT = static_cast<u32>(ContestType::Count);

// A rule twist rolled per contest (spec 1.6). Part of ContestSetup, so replays keep it. Each one only
// overrides numbers (gravity, ground friction) or adds one system (wind), so it adds a value here,
// a name and a key, and a line where it takes effect.
enum class Mutator : u8 { None, LowGravity, Ice, Wind, Count };
inline constexpr u32 MUTATOR_COUNT = static_cast<u32>(Mutator::Count);
inline constexpr std::array<const char*, MUTATOR_COUNT> MUTATOR_NAMES{"", "LOW GRAVITY", "ICE",
                                                                      "STRONG WIND"};
inline constexpr u32 MAX_CONTESTANTS = 4;

// One per player for the whole contest; outlives the rig through falls and respawns.
struct Contestant {
    Blueprint design; // current design: broken parts leave it, picked-up parts join it (spec 1.7)
    ecs::Entity rig;  // core entity; null while waiting to respawn or after elimination
    f32 respawnTimer;
    f32 progress;      // bridge: furthest x reached
    f32 finishTime;    // bridge: contest clock at the finish line
    u16 ringKnockouts; // ring: opponents knocked out
    u16 goals;         // heist
    u16 falls;
    u8 player;
    u8 startSlotIndex;     // start position, a seeded shuffle of the seats (never the seat itself)
    u8 lives;              // ring
    u8 checkpoint;         // bridge
    u8 isFinished;         // bridge
    u8 finishPlace;        // bridge, 1-based
    u8 isEliminated;       // ring
    u8 eliminatedOrder;    // ring, 1 = first out
    f32 edgeRoom;          // sumo: metres from the rig to the nearer edge (ranks those still in at time up)
    f32 holdTime;          // heist: seconds as the crown's last toucher (ranks level goals)
    f32 airborneSeconds;   // seconds since the rig last touched anything
    f32 longestAirSeconds; // longest flight that ended in a landing (for the awards)
    u16 knockouts;         // any contest: rivals that fell soon after this rig hit them (for the awards)
};

// Singleton: the contest's clock. time counts from the end of the countdown and keeps running
// through the outro (hazards keep moving); isEnded is set by the simulation itself when the time
// is up or the rules say so, so a replay ends on the same tick as the match did.
struct ContestClock {
    ContestType contest;
    u8 isStarted;
    u8 isEnded;
    u8 finishCount;
    f32 time;
    f32 firstFinishTime; // < 0 until someone finishes
    f32 killY;
    u8 eliminations;
    Mutator mutator;
};

// Scores, falls, eliminations, ghosts and flights only count while the contest is live: not
// during the countdown, and not during the outro after it ended.
constexpr bool IsContestLive(const ContestClock& c) {
    return c.isStarted != 0 && c.isEnded == 0;
}

// A kinematic hazard and how it moves (driven every tick by MoveHazardSystem).
enum class PathType : u8 { Pendulum, Pusher, Sweeper };
struct KinematicPath {
    PathType type;
    Vec2 anchor;   // pivot (pendulum, sweeper) or centre (pusher)
    f32 amplitude; // radians (pendulum) or metres (pusher)
    f32 period;
    f32 phase;
};

// Tag: the crown ball of the heist.
struct Ball {};

// Ghost mischief (spec 1.6): a player without a rig (waiting to respawn, or out) flies over
// the arena and drops a hazard every ghosts.dropCooldown seconds. Not a physics body.
enum class HazardType : u8 { Banana, Spring, Count };
inline constexpr u32 MAX_HAZARDS = 6; // the oldest goes when another is dropped
struct Ghost {
    Vec2 position;
    f32 cooldown;
    u16 drops;
    u8 player;
    HazardType nextHazard;
};
// A dropped hazard: a small dynamic body that disappears after ghosts.hazardLife seconds.
struct GhostHazard {
    f32 remainingSeconds;
    u8 player;
    HazardType type;
};

// Singleton of the ring contest.
struct RingState {
    ecs::Entity platform;
    f32 halfWidth; // current platform half width
    f32 sweepAngle;
};

// Singleton of the sumo contest: the ring floor, its two lips and how wide it is now.
struct SumoState {
    ecs::Entity floor;
    std::array<ecs::Entity, 2> lips; // left, right
    f32 halfWidth;
};

// Singleton of the heist contest.
struct HeistState {
    ecs::Entity ball;
    Pcg32 rng;
    f32 resetTimer;     // > 0: the ball waits off-field after a goal
    u8 lastTouchPlayer; // player who last touched the ball, or NO_PLAYER
};

// Hill climb: a boulder rolling down the slope, gone once it reaches the foot or grows old.
struct Boulder {
    f32 ageSeconds;
};
// Singleton of the hill climb: when the next boulder rolls off the summit.
struct HillState {
    Pcg32 rng;
    f32 nextBoulderTime; // contest clock time
};

// Layout facts shared with the view and the bots.
inline constexpr f32 BRIDGE_FINISH_X = 96.0f;
inline constexpr std::array<Vec2, 5> BRIDGE_CHECKPOINTS{
    {{-4.0f, 0.0f}, {26.0f, 0.0f}, {46.0f, 0.0f}, {64.5f, 1.3f}, {84.5f, 1.3f}}};
// Gaps between bridge platforms (x ranges): hints for bots, no physics.
inline constexpr std::array<std::array<f32, 2>, 3> BRIDGE_GAPS{
    {{22.0f, 24.5f}, {42.0f, 44.5f}, {80.0f, 82.5f}}};

// Hill climb: a flat start, then three slopes, each steeper (20, 28, 35 degrees), with a flat
// landing between them, up to a flat summit. Points are where each slope starts and ends.
inline constexpr std::array<Vec2, 6> HILL_SLOPES{
    {{0.0f, 0.0f}, {16.0f, 5.82f}, {20.0f, 5.82f}, {36.0f, 14.33f}, {40.0f, 14.33f}, {54.0f, 24.13f}}};
inline constexpr f32 HILL_ROOF = 4.0f; // clearance under the rock roof over each slope
inline constexpr f32 HILL_SUMMIT_END = 64.0f;
inline constexpr f32 HILL_FINISH_X = 58.0f;
inline constexpr std::array<Vec2, 3> HILL_CHECKPOINTS{{{-4.0f, 0.0f}, {18.0f, 5.82f}, {38.0f, 14.33f}}};

// A race (the bridge, the hill): first past finishX wins, the rest by how far they got;
// falling off sends a rig back to its last checkpoint.
struct RaceCourse {
    const Vec2* checkpoints;
    u32 checkpointCount;
    f32 finishX;
    f32 finishY; // the ground at the finish line
};
constexpr bool IsRace(ContestType contest) {
    return contest == ContestType::Bridge || contest == ContestType::Hill;
}
constexpr RaceCourse GetRaceCourse(ContestType contest) {
    if (contest == ContestType::Hill) {
        return RaceCourse{HILL_CHECKPOINTS.data(), static_cast<u32>(HILL_CHECKPOINTS.size()), HILL_FINISH_X,
                          HILL_SLOPES.back().y};
    }
    return RaceCourse{BRIDGE_CHECKPOINTS.data(), static_cast<u32>(BRIDGE_CHECKPOINTS.size()), BRIDGE_FINISH_X,
                      1.3f};
}

// What a contest is made from: everything a replay needs besides the tuning and the inputs.
struct ContestSetup {
    ContestType contest = ContestType::Bridge;
    u32 playerCount = 4;
    std::array<Blueprint, MAX_CONTESTANTS> designs{};
    u64 seed = 1;
    Mutator mutator = Mutator::None;
};

} // namespace nuts_bolts::game
