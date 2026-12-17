#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/event_systems.hpp"
#include "event/events.hpp"
#include "event/level_builder.hpp"
#include "event/rules/event_rule_table.hpp"
#include "event/rules/lives.hpp"
#include "level/level_components.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_util.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

constexpr f32 kLipHalfWidth = 0.2f;
constexpr f32 kLipSink =
    6.0f; // metres the lips drop per metre the ring narrows past minHalf (to below killY)

void buildSumo(ecs::World& w, const Tuning& t, u64) {
    const SumoTuning& s = t.sumo;
    SumoState state{};
    state.halfWidth = s.halfWidth;
    state.floor = spawnLevelBox(w, Vec2{0.0f, -0.5f}, Vec2{s.halfWidth, 0.5f}, s.friction);
    // The lip (tawara) at each edge: a rig has to be pushed over it, not just nudged.
    for (u32 i = 0; i < 2; ++i) {
        const f32 side = i == 0 ? -1.0f : 1.0f;
        state.lips[i] = spawnLevelBox(w, Vec2{side * (s.halfWidth - kLipHalfWidth), s.lipHeight * 0.5f},
                                      Vec2{kLipHalfWidth, s.lipHeight * 0.5f}, s.friction);
        // Kinematic: when the ring shrinks the lips slide in (moveSumoLipSystem) and push whoever
        // stands there inwards, instead of jumping into them.
        b2Body_SetType(w.get<RigidBody>(state.lips[i])->id, b2_kinematicBody);
    }
    w.spawnWith(state);
    getContestClock(w).killY = -8.0f;
}

// The ring's half width at contest time t: full until shrinkDelay, then narrowing to minHalf.
f32 getSumoHalfWidthAt(const SumoTuning& s, f32 t) {
    const f32 half = std::max(s.minHalf, s.halfWidth - std::max(0.0f, t - s.shrinkDelay) * s.shrinkRate);
    if (s.shrinkRate <= 0.0f || half > s.minHalf) {
        return half;
    }
    // Sudden death: suddenDeath seconds after it reached minHalf, it narrows on to finalHalf.
    const f32 atMin = s.shrinkDelay + (s.halfWidth - s.minHalf) / s.shrinkRate;
    const f32 late = t - atMin - s.suddenDeath;
    return late <= 0.0f ? s.minHalf : std::max(s.finalHalf, s.minHalf - late * s.shrinkRate);
}

// Narrows the ring floor (the lips slide in on their own, moveSumoLipSystem).
void setSumoRing(ecs::World& w, SumoState& sumo, f32 half) {
    const SumoTuning& s = getActiveTuning(w).sumo;
    sumo.halfWidth = half;
    const b2BodyId body = w.get<RigidBody>(sumo.floor)->id;
    std::array<b2ShapeId, 4> shapes{};
    const int n = b2Body_GetShapes(body, shapes.data(), static_cast<int>(shapes.size()));
    for (int i = 0; i < n; ++i) {
        b2DestroyShape(shapes[static_cast<std::size_t>(i)], false);
    }
    if (half > 0.0f) { // sudden death ends with no floor at all
        addBox(body, Vec2{half, 0.5f}, Vec2{}, getGroundFriction(w, s.friction), false);
    }
    w.get<StaticBox>(sumo.floor)->halfSize = Vec2{half, 0.5f};
}

SpawnPoint getSumoSpawnPoint(ecs::World&, u8 slot) {
    constexpr std::array<f32, 4> kSpawnXs{-6.5f, 6.5f, -2.2f, 2.2f};
    return SpawnPoint{kSpawnXs[slot % kSpawnXs.size()], 0.0f};
}

// Inside the lips.
SpawnRoom getSumoSpawnRoom(ecs::World& w) {
    const f32 half = std::max(0.0f, ecs::getSingleton<SumoState>(w).halfWidth - 2.0f * kLipHalfWidth);
    return SpawnRoom{-half, half};
}

// Back where it started, pulled in if the ring has narrowed past that spot.
SpawnPoint getSumoRespawnPoint(ecs::World& w, const Contestant& c) {
    const SpawnPoint start = getSumoSpawnPoint(w, c.startSlotIndex);
    const f32 room = std::max(0.5f, ecs::getSingleton<SumoState>(w).halfWidth - 1.2f);
    return SpawnPoint{std::clamp(start.x, -room, room), start.groundY};
}

void tickSumo(ecs::World& w, const ecs::TickContext&) {
    const SumoTuning& s = getActiveTuning(w).sumo;
    SumoState& sumo = ecs::getSingleton<SumoState>(w);
    const f32 target = getSumoHalfWidthAt(s, getContestClock(w).time);
    // In 0.25 m steps (each one rebuilds the floor); a step lands exactly on minHalf and on finalHalf.
    const bool shouldStop = target == s.minHalf || target == s.finalHalf;
    if (sumo.halfWidth - target > 0.25f || (shouldStop && sumo.halfWidth > target)) {
        setSumoRing(w, sumo, target);
    }
    const f32 half = sumo.halfWidth;
    w.query<Contestant>().each([&](ecs::Entity, Contestant& c) {
        const physics::Pose* pose = w.isAlive(c.rig) ? w.get<physics::Pose>(c.rig) : nullptr;
        c.edgeRoom = pose != nullptr ? std::max(0.0f, half - std::fabs(pose->position.x)) : 0.0f;
    });
}

// Ring order, then whoever stands further from the edge: a time-up result is rarely a tie.
bool isAheadInSumo(const Contestant& a, const Contestant& b) {
    if (hasSurvivedLonger(a, b) || hasSurvivedLonger(b, a)) {
        return hasSurvivedLonger(a, b);
    }
    return a.isEliminated == 0 && a.edgeRoom > b.edgeRoom;
}

} // namespace

// Before physics: the sumo lips glide to where the ring's edge will be after this step, so the
// solver pushes anyone standing there inwards during the step.
void moveSumoLipSystem(ecs::World& w, const ecs::TickContext& ctx) {
    w.query<SumoState>().each([&](ecs::Entity, const SumoState& sumo) {
        const ContestClock& clock = getContestClock(w);
        const SumoTuning& s = getActiveTuning(w).sumo;
        const f32 half = getSumoHalfWidthAt(s, clock.isStarted != 0 ? clock.time + ctx.dt : 0.0f);
        for (u32 i = 0; i < 2; ++i) {
            const f32 side = i == 0 ? -1.0f : 1.0f;
            const b2BodyId body = w.get<RigidBody>(sumo.lips[i])->id;
            b2WorldTransform target = b2Body_GetTransform(body);
            // In sudden death the lips sink with the floor, so nothing is left to perch on.
            const f32 sink = std::max(0.0f, s.minHalf - half) * kLipSink;
            target.p = b2ToPos(
                physics::toB2(Vec2{side * std::max(0.0f, half - kLipHalfWidth), s.lipHeight * 0.5f - sink}));
            b2Body_SetTargetTransform(body, target, ctx.dt, true);
        }
    });
}

constinit const ContestRules kSumoRules{
    .name = "SUMO",
    .intro = "Push the others out of the ring. It shrinks, and out of lives is out!",
    .build = &buildSumo,
    .spawnPoint = &getSumoSpawnPoint,
    .spawnRoom = &getSumoSpawnRoom,
    .respawnPoint = &getSumoRespawnPoint,
    .tick = &tickSumo,
    .onFall = &loseLife,
    .isOver = &isLastStanding,
    .isAhead = &isAheadInSumo,
    .describe = &describeLives,
};

} // namespace nuts_bolts::game
