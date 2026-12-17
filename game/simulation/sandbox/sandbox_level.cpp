#include "sandbox/sandbox_level.hpp"

#include <array>

#include "blueprint/starter_blueprint.hpp"
#include "input/input_components.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_spawn.hpp"

namespace nuts_bolts::game {

namespace {

ecs::Entity AddCrate(Arena& arena, Vec2 center, f32 half, f32 density) {
    ecs::World& w = arena.world;
    const ecs::Entity e = w.Spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = physics::ToB2(center);
    bd.userData = physics::ToUserData(e);
    const b2BodyId body = b2CreateBody(arena.physics.Id(), &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.density = density;
    sd.material.friction = 0.7f;
    const b2Polygon box = b2MakeBox(half, half);
    b2CreatePolygonShape(body, &sd, &box);
    w.Add<physics::RigidBody>(e, physics::RigidBody{body});
    w.Add<physics::Pose>(e, physics::ReadPose(body));
    return e;
}

} // namespace

void BuildSandboxLevel(Arena& arena) {
    AddStaticBox(arena, Vec2{0.0f, SANDBOX_GROUND_Y - 1.0f}, Vec2{40.0f, 1.0f});
    AddStaticBox(arena, Vec2{-14.0f, SANDBOX_GROUND_Y - 1.0f}, Vec2{1.0f, 4.0f});       // left wall
    AddStaticBox(arena, Vec2{24.0f, SANDBOX_GROUND_Y + 0.6f}, Vec2{4.0f, 0.6f});        // step
    AddStaticBox(arena, Vec2{12.0f, SANDBOX_GROUND_Y}, Vec2{4.0f, 0.15f}, 0.9f, 0.25f); // ramp
    AddCrate(arena, Vec2{6.0f, SANDBOX_GROUND_Y + 0.5f}, 0.5f, 0.8f);
    AddCrate(arena, Vec2{6.0f, SANDBOX_GROUND_Y + 1.5f}, 0.5f, 0.8f);
}

InputFrame CreateScriptedDriveInput(u64 tick, u32 player) {
    InputFrame f{};
    const u64 t = tick + static_cast<u64>(player) * 37u; // players are out of step
    const u64 phase = (t / 60u) % 8u;                    // one-second phases
    f.moveX = phase < 3 ? i8{100} : (phase < 5 ? i8{-100} : i8{0});
    if (t % 150u < 6u) {
        f.buttons |= ButtonJump;
    }
    f.buttons |= GetActionButton(static_cast<int>((t / 45u) % ACTION_BUTTON_COUNT));
    if (phase == 6) {
        f.buttons |= ButtonPick;
    }
    return f;
}

u64 RunScriptedSandbox(u64 ticks, u32 playerCount) {
    const Tuning tuning = CreateDefaultTuning();
    Arena arena(tuning, ArenaOptions{tuning.gravity});
    BuildSandboxLevel(arena);
    for (u32 p = 0; p < playerCount; ++p) {
        SpawnRig(arena.world, CreateStarterBlueprint(p), static_cast<u8>(p),
                 SANDBOX_SPAWN + Vec2{-6.0f + 4.0f * static_cast<f32>(p), 0.0f}, SANDBOX_GROUND_Y);
    }
    std::array<InputFrame, input::MAX_LOCAL_PLAYERS> frames{};
    playerCount = playerCount < frames.size() ? playerCount : static_cast<u32>(frames.size());
    for (u64 t = 0; t < ticks; ++t) {
        for (u32 p = 0; p < playerCount; ++p) {
            frames[p] = CreateScriptedDriveInput(t, p);
        }
        arena.Step(std::span<const InputFrame>(frames.data(), playerCount));
    }
    return arena.ComputeStateHash();
}

} // namespace nuts_bolts::game
