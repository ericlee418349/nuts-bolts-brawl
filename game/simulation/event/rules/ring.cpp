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
    ring.half = half;
    const b2BodyId body = w.get<RigidBody>(ring.platform)->id;
    std::array<b2ShapeId, 4> shapes{};
    const int n = b2Body_GetShapes(body, shapes.data(), static_cast<int>(shapes.size()));
    for (int i = 0; i < n; ++i) {
        b2DestroyShape(shapes[static_cast<std::size_t>(i)], false);
    }
    addBox(body, Vec2{half, 0.5f}, Vec2{}, groundFriction(w, 0.9f), false);
    w.get<StaticBox>(ring.platform)->halfSize = Vec2{half, 0.5f};
}

void buildRing(ecs::World& w, const Tuning& t, u64) {
    const RingTuning& r = t.levels.ring;
    const ecs::Entity plat = levelBox(w, Vec2{0.0f, -0.5f}, Vec2{r.maxHalf, 0.5f});
    w.spawnWith(RingState{plat, r.maxHalf, 0.0f});
    const ecs::Entity sweeper = kinematicBody(
        w, Vec2{0.0f, r.hubY}, KinematicPath{PathKind::Sweeper, Vec2{0.0f, r.hubY}, 0.0f, 0.0f, 0.0f});
    addBox(w.get<RigidBody>(sweeper)->id, Vec2{r.sweeperHalfLength, r.sweeperHalfThickness}, Vec2{}, 0.6f,
           false);
    eventClock(w).killY = -8.0f;
}

SpawnPoint ringSpawn(ecs::World&, u8 slot) {
    constexpr std::array<f32, 4> kXs{-8.0f, 8.0f, -5.5f, 5.5f};
    return SpawnPoint{kXs[slot % kXs.size()], 0.0f};
}

SpawnRoom ringRoom(ecs::World& w) {
    const f32 half = ecs::singleton<RingState>(w).half - 0.3f;
    return SpawnRoom{-half, half};
}

SpawnPoint ringRespawn(ecs::World& w, const Contestant& c) {
    const f32 side = c.slot % 2 == 0 ? -1.0f : 1.0f;
    return SpawnPoint{side * std::max(2.5f, ecs::singleton<RingState>(w).half - 2.0f), 3.0f};
}

void ringTick(ecs::World& w, const ecs::TickContext& ctx) {
    const EventClock& clock = eventClock(w);
    const RingTuning& r = activeTuning(w).levels.ring;
    RingState& ring = ecs::singleton<RingState>(w);
    if (clock.started != 0) {
        ring.sweepAngle += sweepSpeed(r, clock.time) * ctx.dt;
    }
    const f32 half =
        std::max(r.minHalf, r.maxHalf - std::max(0.0f, clock.time - r.shrinkDelay) * r.shrinkRate);
    if (ring.half - half > 0.25f) {
        setRingPlatform(w, ring, half);
    }
}

} // namespace

f32 sweepSpeed(const RingTuning& r, f32 time) {
    return r.sweepBaseSpeed + r.sweepSpeedGain * time;
}

constinit const EventRules kRingRules{
    .name = "SPIN RING",
    .intro = "Knock the others off. The arm spins faster and the ring shrinks!",
    .build = &buildRing,
    .spawnPoint = &ringSpawn,
    .spawnRoom = &ringRoom,
    .respawnPoint = &ringRespawn,
    .tick = &ringTick,
    .onFall = &loseLife,
    .isOver = &lastStanding,
    .before = &survivedLonger,
    .describe = &describeLives,
};

} // namespace nuts_bolts::game
