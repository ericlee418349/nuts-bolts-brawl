#include <catch2/catch_test_macros.hpp>

#include "alloc_counter.hpp"
#include "assert_capture.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "view/view_components.hpp"
#include "view/view_systems.hpp"

using prosthetic::f32;
using prosthetic::Vec2;
using prosthetic::ecs::Entity;
using prosthetic::ecs::Scheduler;
using prosthetic::ecs::TickContext;
using prosthetic::ecs::World;
using prosthetic::test::AllocScope;
using prosthetic::test::AssertFailure;
using prosthetic::test::ScopedThrowingAsserts;
using namespace prosthetic::view;

namespace {

// A view World with the singletons and the interpolation system. The simulation World is
// only referenced, never touched by these systems.
struct ViewFixture {
    World simulation;
    World w;
    Scheduler s;

    ViewFixture() {
        registerViewComponents(w);
        spawnViewSingletons(w, Camera{{0.0f, 0.0f}, 2.0f, {200.0f, 100.0f}}, simulation);
        s.add(ViewPhase::Animate, "interpolate", &interpolateSystem);
    }

    void frame(prosthetic::u64 tick, f32 alpha) {
        beginViewFrame(w, tick, alpha);
        s.tick(w, TickContext{tick, 0.0f, {}});
    }
};

} // namespace

TEST_CASE("pushSnapshot keeps the previous position and snaps on long jumps", "[view]") {
    SimulationSnapshot s{{0.0f, 0.0f}, {1.0f, 0.0f}};
    pushSnapshot(s, Vec2{2.0f, 0.0f}, 10.0f);
    REQUIRE(s.previous.x == 1.0f);
    REQUIRE(s.current.x == 2.0f);

    // Wrapping around the arena: teleports, so both snapshots jump to the new position.
    pushSnapshot(s, Vec2{-90.0f, 0.0f}, 10.0f);
    REQUIRE(s.previous.x == -90.0f);
    REQUIRE(s.current.x == -90.0f);
}

TEST_CASE("interpolate blends snapshots and clamps alpha", "[view]") {
    const SimulationSnapshot s{{0.0f, 2.0f}, {4.0f, 6.0f}};
    REQUIRE(interpolate(s, 0.0f).x == 0.0f);
    REQUIRE(interpolate(s, 0.25f).x == 1.0f);
    REQUIRE(interpolate(s, 0.25f).y == 3.0f);
    REQUIRE(interpolate(s, 1.0f).x == 4.0f);
    REQUIRE(interpolate(s, -1.0f).x == 0.0f);
    REQUIRE(interpolate(s, 3.0f).x == 4.0f);
}

TEST_CASE("worldToScreen centres the camera and flips y", "[view]") {
    const Camera cam{{10.0f, 5.0f}, 2.0f, {200.0f, 100.0f}};
    const Vec2 centre = worldToScreen(cam, Vec2{10.0f, 5.0f});
    REQUIRE(centre.x == 100.0f);
    REQUIRE(centre.y == 50.0f);
    const Vec2 upRight = worldToScreen(cam, Vec2{11.0f, 6.0f});
    REQUIRE(upRight.x == 102.0f);
    REQUIRE(upRight.y == 48.0f); // +y in the world is up on screen
}

TEST_CASE("interpolateSystem writes RenderTransform from the frame's alpha", "[view]") {
    ViewFixture f;
    const Entity e =
        f.w.spawnWith(SimulationSnapshot{{0.0f, 0.0f}, {8.0f, 0.0f}}, RenderTransform{{0.0f, 0.0f}});
    f.frame(1, 0.5f);
    REQUIRE(f.w.get<RenderTransform>(e)->position.x == 4.0f);
    f.frame(1, 0.75f);
    REQUIRE(f.w.get<RenderTransform>(e)->position.x == 6.0f);
}

TEST_CASE("beginViewFrame records the simulation tick", "[view]") {
    ViewFixture f;
    f.frame(42, 0.0f);
    prosthetic::u64 tick = 0;
    World* source = nullptr;
    f.w.query<SimulationSource>().each([&](Entity, const SimulationSource& s) {
        tick = s.tick;
        source = s.world;
    });
    REQUIRE(tick == 42);
    REQUIRE(source == &f.simulation);
}

TEST_CASE("beginViewFrame asserts without the singletons", "[view]") {
    ScopedThrowingAsserts guard;
    World w;
    registerViewComponents(w);
    REQUIRE_THROWS_AS(beginViewFrame(w, 0, 0.0f), AssertFailure);
}

TEST_CASE("a view frame does not allocate once warmed up", "[view]") {
    ViewFixture f;
    for (int i = 0; i < 64; ++i) {
        f.w.spawnWith(SimulationSnapshot{{0.0f, 0.0f}, {1.0f, 1.0f}}, RenderTransform{{0.0f, 0.0f}});
    }
    f.frame(1, 0.0f); // warm the query caches
    AllocScope scope;
    f.frame(2, 0.5f);
    REQUIRE(scope.count() == 0);
}
