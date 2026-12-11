#include "sandbox/arena.hpp"

#include "core/hash.hpp"
#include "ecs/singleton.hpp"
#include "event/event_components.hpp"
#include "input/player_input.hpp"
#include "replay/highlights.hpp"
#include "replay/replay_components.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_systems.hpp"

namespace prosthetic::game {

void registerSimulationComponents(ecs::World& w) {
    physics::registerPhysicsComponents(w);
    w.registerComponent<input::PlayerInput>("PlayerInput");
    registerRigComponents(w);
    w.registerComponent<Terrain>("Terrain");
    w.registerComponent<StaticBox>("StaticBox");
    w.registerComponent<Contestant>("Contestant");
    w.registerComponent<EventClock>("EventClock");
    w.registerComponent<KinematicPath>("KinematicPath");
    w.registerComponent<Ball>("Ball");
    w.registerComponent<RingState>("RingState");
    w.registerComponent<HeistState>("HeistState");
    w.registerComponent<Ghost>("Ghost");
    w.registerComponent<GhostHazard>("GhostHazard");
    w.registerComponent<InputLog>("InputLog");
    w.registerComponent<SnapshotRing>("SnapshotRing");
    w.registerComponent<HighlightLog>("HighlightLog");
}

Arena::Arena(const Tuning& tuning, const ArenaOptions& options)
    : physics(physics::PhysicsWorldOwner::create(Vec2{0.0f, -options.gravity},
                                                 tuning.physics.hitEventThreshold)) {
    registerSimulationComponents(world);
    physics::spawnPhysicsSingletons(world, physics.id(), static_cast<i32>(tuning.physics.subSteps), 256);
    world.spawnWith(ActiveTuning{tuning});
    world.spawnWith(ArenaState{0, options.killY, 1});
    GameEvents events;
    events.events.reserve(options.eventCapacity);
    world.spawnWith(std::move(events));
    addRigSystems(scheduler);
}

void Arena::step(std::span<const InputFrame> inputs) {
    const f32 dt = 1.0f / ecs::singleton<ActiveTuning>(world).value.physics.tickHz;
    scheduler.tick(world, ecs::TickContext{tick, dt, inputs});
    ++tick;
}

u64 Arena::stateHash() {
    return simulationHash(world);
}

u64 simulationHash(ecs::World& w) {
    Fnv1a64 h;
    w.query<physics::Pose>().each([&](ecs::Entity, const physics::Pose& p) {
        h.value(p.position.x);
        h.value(p.position.y);
        h.value(p.angle);
    });
    h.value(b2World_GetStateHash(ecs::singleton<physics::PhysicsWorld>(w).id));
    return h.digest();
}

ecs::Entity addStaticBox(Arena& arena, Vec2 center, Vec2 halfSize, f32 friction, f32 angle) {
    ecs::World& w = arena.world;
    const ecs::Entity e = w.spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.position = physics::toB2(center);
    bd.rotation = b2MakeRot(angle);
    bd.userData = physics::toUserData(e);
    const b2BodyId body = b2CreateBody(arena.physics.id(), &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.material.friction = friction;
    const b2Polygon box = b2MakeBox(halfSize.x, halfSize.y);
    b2CreatePolygonShape(body, &sd, &box);
    w.add<physics::RigidBody>(e, physics::RigidBody{body});
    w.add<physics::Pose>(e, physics::readPose(body));
    w.add<Terrain>(e);
    w.add<StaticBox>(e, StaticBox{halfSize, angle});
    return e;
}

} // namespace prosthetic::game
