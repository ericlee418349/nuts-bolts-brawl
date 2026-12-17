#include <algorithm>
#include <array>
#include <cstddef>

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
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

using physics::RigidBody;

void setRingPlatform(ecs::World& w, RingState& ring, f32 half) {
    ring.halfWidth = half;
    const b2BodyId body = w.get<RigidBody>(ring.platform)->id;
    std::array<b2ShapeId, 4> shapes{};
    const int n = b2Body_GetShapes(body, shapes.data(), static_cast<int>(shapes.size()));
    for (int i = 0; i < n; ++i) {
        b2DestroyShape(shapes[static_cast<std::size_t>(i)], false);
    }
    addBox(body, Vec2{half, 0.5f}, Vec2{}, getGroundFriction(w, 0.9f), false);
    w.get<StaticBox>(ring.platform)->halfSize = Vec2{half, 0.5f};
}

void buildRing(ecs::World& w, const Tuning& t, u64) {
    const RingTuning& r = t.levels.ring;
    const ecs::Entity plat = spawnLevelBox(w, Vec2{0.0f, -0.5f}, Vec2{r.maxHalf, 0.5f});
    w.spawnWith(RingState{plat, r.maxHalf, 0.0f});
    const ecs::Entity sweeper = spawnKinematicBody(
        w, Vec2{0.0f, r.hubY}, KinematicPath{PathType::Sweeper, Vec2{0.0f, r.hubY}, 0.0f, 0.0f, 0.0f});
    addBox(w.get<RigidBody>(sweeper)->id, Vec2{r.sweeperHalfLength, r.sweeperHalfThickness}, Vec2{}, 0.6f,
           false);
    getContestClock(w).killY = -8.0f;
}

SpawnPoint getRingSpawnPoint(ecs::World&, u8 slot) {
    constexpr std::array<f32, 4> kSpawnXs{-8.0f, 8.0f, -5.5f, 5.5f};
    return SpawnPoint{kSpawnXs[slot % kSpawnXs.size()], 0.0f};
}

SpawnRoom getRingSpawnRoom(ecs::World& w) {
    const f32 half = ecs::getSingleton<RingState>(w).halfWidth - 0.3f;
    return SpawnRoom{-half, half};
}

SpawnPoint getRingRespawnPoint(ecs::World& w, const Contestant& c) {
    const f32 side = c.startSlotIndex % 2 == 0 ? -1.0f : 1.0f;
    return SpawnPoint{side * std::max(2.5f, ecs::getSingleton<RingState>(w).halfWidth - 2.0f), 3.0f};
}

void tickRing(ecs::World& w, const ecs::TickContext& ctx) {
    const ContestClock& clock = getContestClock(w);
    const RingTuning& r = getActiveTuning(w).levels.ring;
    RingState& ring = ecs::getSingleton<RingState>(w);
    if (clock.isStarted != 0) {
        ring.sweepAngle += getSweepSpeed(r, clock.time) * ctx.dt;
    }
    const f32 half =
        std::max(r.minHalf, r.maxHalf - std::max(0.0f, clock.time - r.shrinkDelay) * r.shrinkRate);
    if (ring.halfWidth - half > 0.25f) {
        setRingPlatform(w, ring, half);
    }
}

} // namespace

f32 getSweepSpeed(const RingTuning& r, f32 time) {
    return r.sweepBaseSpeed + r.sweepSpeedGain * time;
}

constinit const ContestRules kRingRules{
    .name = "SPIN RING",
    .intro = "Knock the others off. The arm spins faster and the ring shrinks!",
    .build = &buildRing,
    .spawnPoint = &getRingSpawnPoint,
    .spawnRoom = &getRingSpawnRoom,
    .respawnPoint = &getRingRespawnPoint,
    .tick = &tickRing,
    .onFall = &loseLife,
    .isOver = &isLastStanding,
    .isAhead = &hasSurvivedLonger,
    .describe = &describeLives,
};

} // namespace nuts_bolts::game
