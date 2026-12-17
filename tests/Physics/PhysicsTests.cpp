#include <catch2/catch_test_macros.hpp>

#include "Core/Hash.hpp"
#include "Ecs/EventWorld.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsSystems.hpp"

using namespace nuts_bolts;
using physics::Pose;
using physics::RigidBody;

namespace {

constexpr f32 DT = 1.0f / 60.0f;

struct Fixture {
    ecs::World world;
    ecs::World events;
    ecs::Scheduler scheduler;
    physics::PhysicsWorldOwner owner = physics::PhysicsWorldOwner::Create(Vec2{0.0f, -10.0f}, 1.0f);

    Fixture() {
        physics::RegisterPhysicsComponents(world);
        physics::RegisterPhysicsEvents(events);
        ecs::AttachEventWorld(world, events);
        physics::SpawnPhysicsWorld(world, owner.Id(), 4, 64);
        physics::AddPhysicsSystems(scheduler);
        b2BodyDef ground = b2DefaultBodyDef();
        b2BodyId g = b2CreateBody(owner.Id(), &ground);
        const b2Polygon box = b2MakeBox(20.0f, 0.5f);
        b2ShapeDef sd = b2DefaultShapeDef();
        b2CreatePolygonShape(g, &sd, &box);
    }

    ecs::Entity DropBox(Vec2 at) {
        const ecs::Entity e = world.Spawn();
        b2BodyDef bd = b2DefaultBodyDef();
        bd.type = b2_dynamicBody;
        bd.position = physics::ToB2(at);
        bd.userData = physics::ToUserData(e);
        const b2BodyId body = b2CreateBody(owner.Id(), &bd);
        const b2Polygon box = b2MakeBox(0.5f, 0.5f);
        b2ShapeDef sd = b2DefaultShapeDef();
        sd.enableHitEvents = true;
        b2CreatePolygonShape(body, &sd, &box);
        world.Add<RigidBody>(e, RigidBody{body});
        world.Add<Pose>(e, physics::ReadPose(body));
        return e;
    }

    void RunTicks(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            scheduler.Tick(world, ecs::TickContext{static_cast<u64>(i), DT, {}});
        }
    }
};

} // namespace

TEST_CASE("a dropped box comes to rest on the ground", "[physics]") {
    Fixture f;
    const ecs::Entity box = f.DropBox(Vec2{0.0f, 5.0f});
    f.RunTicks(180);
    const Pose& p = *f.world.Get<Pose>(box);
    CHECK(p.position.y > 0.95f);
    CHECK(p.position.y < 1.05f);
}

TEST_CASE("hit events name the entities that touched", "[physics]") {
    Fixture f;
    const ecs::Entity a = f.DropBox(Vec2{0.0f, 2.0f});
    const ecs::Entity b = f.DropBox(Vec2{0.0f, 6.0f});
    bool hasSeenPair = false;
    for (int i = 0; i < 120 && !hasSeenPair; ++i) {
        f.RunTicks(1);
        f.events.Query<physics::HitEvent>().Each([&](ecs::Entity, const physics::HitEvent& h) {
            hasSeenPair = hasSeenPair || (h.a == a && h.b == b) || (h.a == b && h.b == a);
        });
    }
    CHECK(hasSeenPair);
}

TEST_CASE("the same setup steps to the same poses", "[physics][determinism]") {
    auto runOnce = [] {
        Fixture f;
        for (int i = 0; i < 8; ++i) {
            f.DropBox(Vec2{-3.0f + 0.7f * static_cast<f32>(i), 2.0f + 1.3f * static_cast<f32>(i)});
        }
        f.RunTicks(240);
        Fnv1a64 h;
        f.world.Query<Pose>().Each([&](ecs::Entity, const Pose& p) {
            h.AddValue(p.position.x);
            h.AddValue(p.position.y);
            h.AddValue(p.angle);
        });
        return h.Digest();
    };
    CHECK(runOnce() == runOnce());
}

TEST_CASE("DestroyBodyEntity removes the body and the entity", "[physics]") {
    Fixture f;
    const ecs::Entity box = f.DropBox(Vec2{0.0f, 3.0f});
    const b2BodyId body = f.world.Get<RigidBody>(box)->id;
    physics::DestroyBodyEntity(f.world, box);
    CHECK_FALSE(f.world.IsAlive(box));
    CHECK_FALSE(b2Body_IsValid(body));
}
