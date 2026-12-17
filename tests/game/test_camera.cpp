#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <optional>

#include "arena/arena.hpp"
#include "blueprint/starter_blueprint.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_spawn.hpp"
#include "tuning/tuning.hpp"
#include "view/arena_view.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

TEST_CASE("camera: easing is per second, so frame length does not change the path", "[game][view]") {
    // At 60 Hz it is exactly the per-frame share it always was.
    REQUIRE(ComputeEaseShare(0.08f, 1.0f / 60.0f) == Catch::Approx(0.08f));
    // One late frame (a dropped vsync) closes as much as the two frames it replaced.
    const f32 twoFrames = 1.0f - (1.0f - 0.08f) * (1.0f - 0.08f);
    REQUIRE(ComputeEaseShare(0.08f, 2.0f / 60.0f) == Catch::Approx(twoFrames));
    // A 144 Hz screen takes smaller steps that add up to the same.
    const f32 small = ComputeEaseShare(0.08f, 1.0f / 144.0f);
    f32 left = 1.0f;
    for (int i = 0; i < 144; ++i) {
        left *= 1.0f - small;
    }
    f32 left60 = 1.0f;
    for (int i = 0; i < 60; ++i) {
        left60 *= 1.0f - 0.08f;
    }
    REQUIRE(left == Catch::Approx(left60).epsilon(1e-3));
    REQUIRE(ComputeEaseShare(0.08f, 0.0f) == Catch::Approx(0.0f));
}

TEST_CASE("camera: overlays follow the drawn (interpolated) body, not the last tick", "[game][view]") {
    // Falling freely, the core moves every tick.
    Arena arena{CreateDefaultTuning(), ArenaOptions{CreateDefaultTuning().gravity}};
    const ecs::Entity rig = SpawnRig(arena.world, CreateStarterBlueprint(0), 0, Vec2{}, -50.0f);
    ArenaView view(nullptr, arena, SDL_FRect{0.0f, 0.0f, 640.0f, 480.0f}, 24.0f);
    const std::array<InputFrame, 4> still{};
    for (int i = 0; i < 10; ++i) {
        arena.Step(still);
    }
    view.Sync(0.0f, 1.0f / 60.0f);
    const Vec2 before = arena.world.Get<physics::Pose>(rig)->position;
    arena.Step(still);
    const Vec2 after = arena.world.Get<physics::Pose>(rig)->position;
    REQUIRE(after.y < before.y - 1e-3f);

    view.Sync(0.5f, 1.0f / 60.0f);
    const std::optional<Vec2> drawn = view.GetSmoothPosition(rig);
    REQUIRE(drawn.has_value());
    REQUIRE(drawn->x == Catch::Approx((before.x + after.x) * 0.5f).margin(1e-4));
    REQUIRE(drawn->y == Catch::Approx((before.y + after.y) * 0.5f).margin(1e-4));
    REQUIRE_FALSE(view.GetSmoothPosition(ecs::Entity{}).has_value());
}
