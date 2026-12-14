#include "sandbox/arena.hpp"

#include <atomic>

#include "core/hash.hpp"
#include "ecs/singleton.hpp"
#include "event/event_components.hpp"
#include "input/player_input.hpp"
#include "replay/replay_components.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_systems.hpp"

namespace nuts_bolts::game {

namespace {

std::atomic<u64> gArenaSerial{0};

// The rules' state, not only the bodies: a score, a life or a clock that drifted is a desync
// even while every body is where it should be.
void hashEventState(ecs::World& w, Fnv1a64& h) {
    w.query<EventClock>().each([&](ecs::Entity, const EventClock& c) {
        h.value(c.started);
        h.value(c.ended);
        h.value(c.finishCount);
        h.value(c.eliminations);
        h.value(c.time);
        h.value(c.firstFinishTime);
    });
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        h.value(c.player);
        h.value(c.slot);
        h.value(c.design.count);
        h.value(c.respawnTimer);
        h.value(c.progress);
        h.value(c.finishTime);
        h.value(c.kos);
        h.value(c.goals);
        h.value(c.falls);
        h.value(c.lives);
        h.value(c.checkpoint);
        h.value(c.finished);
        h.value(c.finishPlace);
        h.value(c.eliminated);
        h.value(c.eliminatedOrder);
        h.value(c.edgeRoom);
        h.value(c.holdTime);
    });
    w.query<HillState>().each([&](ecs::Entity, const HillState& s) { h.value(s.nextBoulder); });
    w.query<Boulder>().each([&](ecs::Entity, const Boulder& b) { h.value(b.age); });
    w.query<Ghost>().each([&](ecs::Entity, const Ghost& g) {
        h.value(g.player);
        h.value(g.pos.x);
        h.value(g.pos.y);
        h.value(g.cooldown);
        h.value(g.drops);
    });
    w.query<RingState>().each([&](ecs::Entity, const RingState& r) {
        h.value(r.half);
        h.value(r.sweepAngle);
    });
    w.query<SumoState>().each([&](ecs::Entity, const SumoState& s) { h.value(s.half); });
    w.query<HeistState>().each([&](ecs::Entity, const HeistState& s) {
        h.value(s.resetTimer);
        h.value(s.lastTouch);
    });
}

// Rig timers and meters: fuel, cooldowns and stress steer the next ticks, so a drift here is
// a desync before any body moves differently.
void hashRigState(ecs::World& w, Fnv1a64& h) {
    w.query<Rig>().each([&](ecs::Entity, const Rig& r) {
        h.value(r.player);
        h.value(r.jumpCooldown);
        h.value(r.breakCooldown);
        h.value(r.pickHold);
        h.value(r.breakCount);
        h.value(r.lastHitBy);
    });
    w.query<PartStress>().each([&](ecs::Entity, const PartStress& s) { h.value(s.stress); });
    w.query<Thruster>().each([&](ecs::Entity, const Thruster& t) {
        h.value(t.fuel);
        h.value(t.locked);
    });
    w.query<Punch>().each([&](ecs::Entity, const Punch& p) {
        h.value(p.timer);
        h.value(p.landed);
    });
    w.query<Horn>().each([&](ecs::Entity, const Horn& o) { h.value(o.cooldown); });
    w.query<Grip>().each([&](ecs::Entity, const Grip& g) {
        h.value(g.cooldown);
        h.value(g.closed);
    });
    w.query<Magnet>().each([&](ecs::Entity, const Magnet& m) { h.value(m.on); });
    w.query<Suction>().each([&](ecs::Entity, const Suction& s) {
        h.value(s.stuck);
        h.value(s.rest);
        h.value(static_cast<u8>(B2_IS_NON_NULL(s.joint) ? 1 : 0));
    });
    w.query<Tape>().each([&](ecs::Entity, const Tape& t) { h.value(t.count); });
}

} // namespace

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
    w.registerComponent<SumoState>("SumoState");
    w.registerComponent<HeistState>("HeistState");
    w.registerComponent<HillState>("HillState");
    w.registerComponent<Boulder>("Boulder");
    w.registerComponent<Ghost>("Ghost");
    w.registerComponent<GhostHazard>("GhostHazard");
    w.registerComponent<InputLog>("InputLog");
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
    serial = gArenaSerial.fetch_add(1, std::memory_order_relaxed) + 1;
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
    hashEventState(w, h);
    hashRigState(w, h);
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

} // namespace nuts_bolts::game
