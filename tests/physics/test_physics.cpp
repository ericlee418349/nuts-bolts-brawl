#include <catch2/catch_test_macros.hpp>

#include "core/hash.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"

using namespace nuts_bolts;
using physics::Pose;
using physics::RigidBody;

namespace {

constexpr f32 kDt = 1.0f / 60.0f;

struct Fixture {
    ecs::World world;
    ecs::Scheduler scheduler;
    physics::PhysicsWorldOwner owner = physics::PhysicsWorldOwner::create(Vec2{0.0f, -10.0f}, 1.0f);

    Fixture() {
        physics::registerPhysicsComponents(world);
        physics::spawnPhysicsSingletons(world, owner.id(), 4, 64);
        physics::addPhysicsSystems(scheduler);
        b2BodyDef ground = b2DefaultBodyDef();
        b2BodyId g = b2CreateBody(owner.id(), &ground);
        const b2Polygon box = b2MakeBox(20.0f, 0.5f);
        b2ShapeDef sd = b2DefaultShapeDef();
        b2CreatePolygonShape(g, &sd, &box);
    }

    ecs::Entity dropBox(Vec2 at) {
        const ecs::Entity e = world.spawn();
        b2BodyDef bd = b2DefaultBodyDef();
        bd.type = b2_dynamicBody;
        bd.position = physics::toB2(at);
        bd.userData = physics::toUserData(e);
        const b2BodyId body = b2CreateBody(owner.id(), &bd);
        const b2Polygon box = b2MakeBox(0.5f, 0.5f);
        b2ShapeDef sd = b2DefaultShapeDef();
        sd.enableHitEvents = true;
        b2CreatePolygonShape(body, &sd, &box);
        world.add<RigidBody>(e, RigidBody{body});
        world.add<Pose>(e, physics::readPose(body));
        return e;
    }

    void runTicks(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            scheduler.tick(world, ecs::TickContext{static_cast<u64>(i), kDt, {}});
        }
    }
};

} // namespace

TEST_CASE("a dropped box comes to rest on the ground", "[physics]") {
    Fixture f;
    const ecs::Entity box = f.dropBox(Vec2{0.0f, 5.0f});
    f.runTicks(180);
    const Pose& p = *f.world.get<Pose>(box);
    CHECK(p.position.y > 0.95f);
    CHECK(p.position.y < 1.05f);
}

TEST_CASE("hit events name the entities that touched", "[physics]") {
    Fixture f;
    const ecs::Entity a = f.dropBox(Vec2{0.0f, 2.0f});
    const ecs::Entity b = f.dropBox(Vec2{0.0f, 6.0f});
    bool hasSeenPair = false;
    for (int i = 0; i < 120 && !hasSeenPair; ++i) {
        f.runTicks(1);
        for (const physics::HitEvent& h : ecs::getSingleton<physics::PhysicsEvents>(f.world).hits) {
            hasSeenPair = hasSeenPair || (h.a == a && h.b == b) || (h.a == b && h.b == a);
        }
    }
    CHECK(hasSeenPair);
}

TEST_CASE("the same setup steps to the same poses", "[physics][determinism]") {
    auto runOnce = [] {
        Fixture f;
        for (int i = 0; i < 8; ++i) {
            f.dropBox(Vec2{-3.0f + 0.7f * static_cast<f32>(i), 2.0f + 1.3f * static_cast<f32>(i)});
        }
        f.runTicks(240);
        Fnv1a64 h;
        f.world.query<Pose>().each([&](ecs::Entity, const Pose& p) {
            h.addValue(p.position.x);
            h.addValue(p.position.y);
            h.addValue(p.angle);
        });
        return h.digest();
    };
    CHECK(runOnce() == runOnce());
}

TEST_CASE("destroyBodyEntity removes the body and the entity", "[physics]") {
    Fixture f;
    const ecs::Entity box = f.dropBox(Vec2{0.0f, 3.0f});
    const b2BodyId body = f.world.get<RigidBody>(box)->id;
    physics::destroyBodyEntity(f.world, box);
    CHECK_FALSE(f.world.isAlive(box));
    CHECK_FALSE(b2Body_IsValid(body));
}
