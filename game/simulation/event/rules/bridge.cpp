#include <cstddef>

#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "event/level_builder.hpp"
#include "event/rules/event_rule_table.hpp"
#include "event/rules/race.hpp"
#include "physics/physics_systems.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

// Round, low-friction bob: rigs slide off instead of riding along. The rod is a sensor (drawn,
// never collides), or spiky rigs would hang on it.
void spawnPendulum(ecs::World& w, const PendulumTuning& h, const BridgeTuning& b) {
    const ecs::Entity e = spawnKinematicBody(
        w, Vec2{h.x, h.pivotY},
        KinematicPath{PathType::Pendulum, Vec2{h.x, h.pivotY}, h.amplitude, h.period, h.phase});
    const b2BodyId body = w.get<RigidBody>(e)->id;
    addBox(body, Vec2{0.1f, h.length * 0.5f}, Vec2{0.0f, -h.length * 0.5f}, b.pendulumFriction, true);
    addCircle(body, b.pendulumBobRadius, Vec2{0.0f, -h.length}, b.pendulumFriction);
}

void spawnPusher(ecs::World& w, const PusherTuning& h) {
    const ecs::Entity e = spawnKinematicBody(
        w, Vec2{h.x, h.y}, KinematicPath{PathType::Pusher, Vec2{h.x, h.y}, h.amplitude, h.period, h.phase});
    addBox(w.get<RigidBody>(e)->id, Vec2{h.halfW, h.halfH}, Vec2{}, 0.6f, false);
}

// The hazards whose x lies in [x0, x1), right after that platform, so creation order (and with
// it the simulation) only depends on the layout.
void spawnHazardsOn(ecs::World& w, const BridgeTuning& b, f32 x0, f32 x1) {
    for (const PendulumTuning& h : b.pendulums) {
        if (h.x >= x0 && h.x < x1) {
            spawnPendulum(w, h, b);
        }
    }
    for (const PusherTuning& h : b.pushers) {
        if (h.x >= x0 && h.x < x1) {
            spawnPusher(w, h);
        }
    }
}

void buildBridge(ecs::World& w, const Tuning& t, u64) {
    const BridgeTuning& b = t.levels.bridge;
    spawnWall(w, -10.5f, -0.7f, 6.0f);
    spawnPlatform(w, -10.0f, 22.0f, 0.0f);
    spawnHazardsOn(w, b, -10.0f, 22.0f);
    spawnPlatform(w, 24.5f, 28.0f, 0.0f);
    spawnPlatform(w, 28.0f, 39.0f, 0.0f, b.conveyorSpeed);
    spawnPlatform(w, 39.0f, 42.0f, 0.0f);
    spawnPlatform(w, 44.5f, 62.0f, 0.0f);
    spawnHazardsOn(w, b, 44.5f, 62.0f);
    // A slope up to the high section: a sheer 1.3 m step held every wheeled rig up for ten
    // seconds or more while thrusters just flew over it.
    spawnRamp(w, Vec2{59.4f, 0.0f}, Vec2{62.2f, 1.3f});
    spawnPlatform(w, 62.0f, 80.0f, 1.3f);
    spawnHazardsOn(w, b, 62.0f, 80.0f);
    spawnPlatform(w, 82.5f, 101.0f, 1.3f);
    spawnPlatform(w, 86.0f, 92.0f, 1.4f, b.finalConveyorSpeed);
    spawnWall(w, 101.5f, 0.6f, 8.0f);
    getContestClock(w).killY = -10.0f;
}

// Wider apart than the prototype's 2.4 m: rigs spawned overlapping break each other's parts.
SpawnPoint getBridgeSpawnPoint(ecs::World&, u8 slot) {
    return SpawnPoint{-7.0f + static_cast<f32>(slot) * 3.4f, 0.0f};
}

// From the back wall to short of the first pendulum's swing.
SpawnRoom getBridgeSpawnRoom(ecs::World&) {
    return SpawnRoom{-10.0f, 9.0f};
}

void describeBridge(const Contestant& c, char* out, std::size_t size) {
    describeRace(getRaceCourse(ContestType::Bridge), c, out, size);
}

} // namespace

constinit const ContestRules kBridgeRules{
    .name = "NARROW BRIDGE",
    .intro = "Race to the flag. Mind the pendulums, pushers and backward belts!",
    .build = &buildBridge,
    .spawnPoint = &getBridgeSpawnPoint,
    .spawnRoom = &getBridgeSpawnRoom,
    .respawnPoint = &getRaceRespawnPoint,
    .tick = &tickRace,
    .onFall = &allowRespawn,
    .isOver = &isRaceOver,
    .isAhead = &isAheadInRace,
    .describe = &describeBridge,
};

} // namespace nuts_bolts::game
