#include <algorithm>
#include <array>
#include <cstddef>

#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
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

using physics::RigidBody;

void SetRingPlatform(ecs::World& w, RingState& ring, f32 half) {
    ring.halfWidth = half;
    const b2BodyId body = w.Get<RigidBody>(ring.platform)->id;
    std::array<b2ShapeId, 4> shapes{};
    const int n = b2Body_GetShapes(body, shapes.data(), static_cast<int>(shapes.size()));
    for (int i = 0; i < n; ++i) {
        b2DestroyShape(shapes[static_cast<std::size_t>(i)], false);
    }
    AddBox(body, Vec2{half, 0.5f}, Vec2{}, GetGroundFriction(w, 0.9f), false);
    w.Get<StaticBox>(ring.platform)->halfSize = Vec2{half, 0.5f};
}

void BuildRing(ecs::World& w, const Tuning& t, u64) {
    const RingTuning& r = t.levels.ring;
    const ecs::Entity plat = SpawnLevelBox(w, Vec2{0.0f, -0.5f}, Vec2{r.maxHalf, 0.5f});
    w.SpawnWith(RingState{plat, r.maxHalf, 0.0f});
    const ecs::Entity sweeper = SpawnKinematicBody(
        w, Vec2{0.0f, r.hubY}, KinematicPath{PathType::Sweeper, Vec2{0.0f, r.hubY}, 0.0f, 0.0f, 0.0f});
    AddBox(w.Get<RigidBody>(sweeper)->id, Vec2{r.sweeperHalfLength, r.sweeperHalfThickness}, Vec2{}, 0.6f,
           false);
    GetContestClock(w).killY = -8.0f;
}

SpawnPoint GetRingSpawnPoint(ecs::World&, u8 slot) {
    constexpr std::array<f32, 4> SPAWN_XS{-8.0f, 8.0f, -5.5f, 5.5f};
    return SpawnPoint{SPAWN_XS[slot % SPAWN_XS.size()], 0.0f};
}

SpawnRoom GetRingSpawnRoom(ecs::World& w) {
    const f32 half = ecs::GetSingleton<RingState>(w).halfWidth - 0.3f;
    return SpawnRoom{-half, half};
}

SpawnPoint GetRingRespawnPoint(ecs::World& w, const Contestant& c) {
    const f32 side = c.startSlotIndex % 2 == 0 ? -1.0f : 1.0f;
    return SpawnPoint{side * std::max(2.5f, ecs::GetSingleton<RingState>(w).halfWidth - 2.0f), 3.0f};
}

void TickRing(ecs::World& w, const ecs::TickContext& ctx) {
    const ContestClock& clock = GetContestClock(w);
    const RingTuning& r = GetActiveTuning(w).levels.ring;
    RingState& ring = ecs::GetSingleton<RingState>(w);
    if (clock.isStarted != 0) {
        ring.sweepAngle += GetSweepSpeed(r, clock.time) * ctx.dt;
    }
    const f32 half =
        std::max(r.minHalf, r.maxHalf - std::max(0.0f, clock.time - r.shrinkDelay) * r.shrinkRate);
    if (ring.halfWidth - half > 0.25f) {
        SetRingPlatform(w, ring, half);
    }
}

} // namespace

f32 GetSweepSpeed(const RingTuning& r, f32 time) {
    return r.sweepBaseSpeed + r.sweepSpeedGain * time;
}

constinit const ContestRules RING_RULES{
    .name = "SPIN RING",
    .intro = "Knock the others off. The arm spins faster and the ring shrinks!",
    .build = &BuildRing,
    .spawnPoint = &GetRingSpawnPoint,
    .spawnRoom = &GetRingSpawnRoom,
    .respawnPoint = &GetRingRespawnPoint,
    .tick = &TickRing,
    .onFall = &LoseLife,
    .isOver = &IsLastStanding,
    .isAhead = &HasSurvivedLonger,
    .describe = &DescribeLives,
};

} // namespace nuts_bolts::game
