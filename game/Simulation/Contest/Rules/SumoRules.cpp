#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Contest/ContestSystems.hpp"
#include "Contest/LevelBuilder.hpp"
#include "Contest/Rules/ContestRuleTable.hpp"
#include "Contest/Rules/LivesRules.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Level/LevelComponents.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigUtil.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

constexpr f32 LIP_HALF_WIDTH = 0.2f;
constexpr f32 LIP_SINK =
    6.0f; // metres the lips drop per metre the ring narrows past minHalf (to below killY)

void BuildSumo(ecs::World& w, const Tuning& t, u64) {
    const SumoTuning& s = t.sumo;
    SumoState state{};
    state.halfWidth = s.halfWidth;
    state.floor = SpawnLevelBox(w, Vec2{0.0f, -0.5f}, Vec2{s.halfWidth, 0.5f}, s.friction);
    // The lip (tawara) at each edge: a rig has to be pushed over it, not just nudged.
    for (u32 i = 0; i < 2; ++i) {
        const f32 side = i == 0 ? -1.0f : 1.0f;
        state.lips[i] = SpawnLevelBox(w, Vec2{side * (s.halfWidth - LIP_HALF_WIDTH), s.lipHeight * 0.5f},
                                      Vec2{LIP_HALF_WIDTH, s.lipHeight * 0.5f}, s.friction);
        // Kinematic: when the ring shrinks the lips slide in (MoveSumoLipSystem) and push whoever
        // stands there inwards, instead of jumping into them.
        b2Body_SetType(w.Get<RigidBody>(state.lips[i])->id, b2_kinematicBody);
    }
    w.SpawnWith(state);
    GetContestClock(w).killY = -8.0f;
}

// The ring's half width at contest time t: full until shrinkDelay, then narrowing to minHalf.
f32 GetSumoHalfWidthAt(const SumoTuning& s, f32 t) {
    const f32 half = std::max(s.minHalf, s.halfWidth - std::max(0.0f, t - s.shrinkDelay) * s.shrinkRate);
    if (s.shrinkRate <= 0.0f || half > s.minHalf) {
        return half;
    }
    // Sudden death: suddenDeath seconds after it reached minHalf, it narrows on to finalHalf.
    const f32 atMin = s.shrinkDelay + (s.halfWidth - s.minHalf) / s.shrinkRate;
    const f32 late = t - atMin - s.suddenDeath;
    return late <= 0.0f ? s.minHalf : std::max(s.finalHalf, s.minHalf - late * s.shrinkRate);
}

// Narrows the ring floor (the lips slide in on their own, MoveSumoLipSystem).
void SetSumoRing(ecs::World& w, SumoState& sumo, f32 half) {
    const SumoTuning& s = GetActiveTuning(w).sumo;
    sumo.halfWidth = half;
    const b2BodyId body = w.Get<RigidBody>(sumo.floor)->id;
    std::array<b2ShapeId, 4> shapes{};
    const int n = b2Body_GetShapes(body, shapes.data(), static_cast<int>(shapes.size()));
    for (int i = 0; i < n; ++i) {
        b2DestroyShape(shapes[static_cast<std::size_t>(i)], false);
    }
    if (half > 0.0f) { // sudden death ends with no floor at all
        AddBox(body, Vec2{half, 0.5f}, Vec2{}, GetGroundFriction(w, s.friction), false);
    }
    w.Get<StaticBox>(sumo.floor)->halfSize = Vec2{half, 0.5f};
}

SpawnPoint GetSumoSpawnPoint(ecs::World&, u8 slot) {
    constexpr std::array<f32, 4> SPAWN_XS{-6.5f, 6.5f, -2.2f, 2.2f};
    return SpawnPoint{SPAWN_XS[slot % SPAWN_XS.size()], 0.0f};
}

// Inside the lips.
SpawnRoom GetSumoSpawnRoom(ecs::World& w) {
    const f32 half = std::max(0.0f, ecs::GetSingleton<SumoState>(w).halfWidth - 2.0f * LIP_HALF_WIDTH);
    return SpawnRoom{-half, half};
}

// Back where it started, pulled in if the ring has narrowed past that spot.
SpawnPoint GetSumoRespawnPoint(ecs::World& w, const Contestant& c) {
    const SpawnPoint start = GetSumoSpawnPoint(w, c.startSlotIndex);
    const f32 room = std::max(0.5f, ecs::GetSingleton<SumoState>(w).halfWidth - 1.2f);
    return SpawnPoint{std::clamp(start.x, -room, room), start.groundY};
}

void TickSumo(ecs::World& w, const ecs::TickContext&) {
    const SumoTuning& s = GetActiveTuning(w).sumo;
    SumoState& sumo = ecs::GetSingleton<SumoState>(w);
    const f32 target = GetSumoHalfWidthAt(s, GetContestClock(w).time);
    // In 0.25 m steps (each one rebuilds the floor); a step lands exactly on minHalf and on finalHalf.
    const bool shouldStop = target == s.minHalf || target == s.finalHalf;
    if (sumo.halfWidth - target > 0.25f || (shouldStop && sumo.halfWidth > target)) {
        SetSumoRing(w, sumo, target);
    }
    const f32 half = sumo.halfWidth;
    w.Query<Contestant>().Each([&](ecs::Entity, Contestant& c) {
        const physics::Pose* pose = w.IsAlive(c.rig) ? w.Get<physics::Pose>(c.rig) : nullptr;
        c.edgeRoom = pose != nullptr ? std::max(0.0f, half - std::fabs(pose->position.x)) : 0.0f;
    });
}

// Ring order, then whoever stands further from the edge: a time-up result is rarely a tie.
bool IsAheadInSumo(const Contestant& a, const Contestant& b) {
    if (HasSurvivedLonger(a, b) || HasSurvivedLonger(b, a)) {
        return HasSurvivedLonger(a, b);
    }
    return a.isEliminated == 0 && a.edgeRoom > b.edgeRoom;
}

} // namespace

// Before physics: the sumo lips glide to where the ring's edge will be after this step, so the
// solver pushes anyone standing there inwards during the step.
void MoveSumoLipSystem(ecs::World& w, const ecs::TickContext& ctx) {
    w.Query<SumoState>().Each([&](ecs::Entity, const SumoState& sumo) {
        const ContestClock& clock = GetContestClock(w);
        const SumoTuning& s = GetActiveTuning(w).sumo;
        const f32 half = GetSumoHalfWidthAt(s, clock.isStarted != 0 ? clock.time + ctx.dt : 0.0f);
        for (u32 i = 0; i < 2; ++i) {
            const f32 side = i == 0 ? -1.0f : 1.0f;
            const b2BodyId body = w.Get<RigidBody>(sumo.lips[i])->id;
            b2WorldTransform target = b2Body_GetTransform(body);
            // In sudden death the lips sink with the floor, so nothing is left to perch on.
            const f32 sink = std::max(0.0f, s.minHalf - half) * LIP_SINK;
            target.p = b2ToPos(
                physics::ToB2(Vec2{side * std::max(0.0f, half - LIP_HALF_WIDTH), s.lipHeight * 0.5f - sink}));
            b2Body_SetTargetTransform(body, target, ctx.dt, true);
        }
    });
}

constinit const ContestRules SUMO_RULES{
    .name = "SUMO",
    .intro = "Push the others out of the ring. It shrinks, and out of lives is out!",
    .build = &BuildSumo,
    .spawnPoint = &GetSumoSpawnPoint,
    .spawnRoom = &GetSumoSpawnRoom,
    .respawnPoint = &GetSumoRespawnPoint,
    .tick = &TickSumo,
    .onFall = &LoseLife,
    .isOver = &IsLastStanding,
    .isAhead = &IsAheadInSumo,
    .describe = &DescribeLives,
};

} // namespace nuts_bolts::game
