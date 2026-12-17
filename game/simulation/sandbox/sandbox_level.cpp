#include "sandbox/sandbox_level.hpp"

#include <array>

#include "blueprint/starter_blueprint.hpp"
#include "input/input_components.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_spawn.hpp"

namespace nuts_bolts::game {

namespace {

ecs::Entity addCrate(Arena& arena, Vec2 center, f32 half, f32 density) {
    ecs::World& w = arena.world;
    const ecs::Entity e = w.spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = physics::toB2(center);
    bd.userData = physics::toUserData(e);
    const b2BodyId body = b2CreateBody(arena.physics.id(), &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.density = density;
    sd.material.friction = 0.7f;
    const b2Polygon box = b2MakeBox(half, half);
    b2CreatePolygonShape(body, &sd, &box);
    w.add<physics::RigidBody>(e, physics::RigidBody{body});
    w.add<physics::Pose>(e, physics::readPose(body));
    return e;
}

} // namespace

void buildSandboxLevel(Arena& arena) {
    addStaticBox(arena, Vec2{0.0f, kSandboxGroundY - 1.0f}, Vec2{40.0f, 1.0f});
    addStaticBox(arena, Vec2{-14.0f, kSandboxGroundY - 1.0f}, Vec2{1.0f, 4.0f});       // left wall
    addStaticBox(arena, Vec2{24.0f, kSandboxGroundY + 0.6f}, Vec2{4.0f, 0.6f});        // step
    addStaticBox(arena, Vec2{12.0f, kSandboxGroundY}, Vec2{4.0f, 0.15f}, 0.9f, 0.25f); // ramp
    addCrate(arena, Vec2{6.0f, kSandboxGroundY + 0.5f}, 0.5f, 0.8f);
    addCrate(arena, Vec2{6.0f, kSandboxGroundY + 1.5f}, 0.5f, 0.8f);
}

InputFrame createScriptedDriveInput(u64 tick, u32 player) {
    InputFrame f{};
    const u64 t = tick + static_cast<u64>(player) * 37u; // players are out of step
    const u64 phase = (t / 60u) % 8u;                    // one-second phases
    f.moveX = phase < 3 ? i8{100} : (phase < 5 ? i8{-100} : i8{0});
    if (t % 150u < 6u) {
        f.buttons |= kButtonJump;
    }
    f.buttons |= getActionButton(static_cast<int>((t / 45u) % kActionButtonCount));
    if (phase == 6) {
        f.buttons |= kButtonPick;
    }
    return f;
}

u64 runScriptedSandbox(u64 ticks, u32 playerCount) {
    const Tuning tuning = createDefaultTuning();
    Arena arena(tuning, ArenaOptions{tuning.gravity});
    buildSandboxLevel(arena);
    for (u32 p = 0; p < playerCount; ++p) {
        spawnRig(arena.world, createStarterBlueprint(p), static_cast<u8>(p),
                 kSandboxSpawn + Vec2{-6.0f + 4.0f * static_cast<f32>(p), 0.0f}, kSandboxGroundY);
    }
    std::array<InputFrame, input::kMaxLocalPlayers> frames{};
    playerCount = playerCount < frames.size() ? playerCount : static_cast<u32>(frames.size());
    for (u64 t = 0; t < ticks; ++t) {
        for (u32 p = 0; p < playerCount; ++p) {
            frames[p] = createScriptedDriveInput(t, p);
        }
        arena.step(std::span<const InputFrame>(frames.data(), playerCount));
    }
    return arena.computeStateHash();
}

} // namespace nuts_bolts::game
