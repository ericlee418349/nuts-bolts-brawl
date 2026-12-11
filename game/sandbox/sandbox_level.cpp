#include "sandbox/sandbox_level.hpp"

#include <array>

#include "input/input_components.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_spawn.hpp"

namespace prosthetic::game {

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

void bind(Blueprint& bp, i32 node, u32 key, i8 value) {
    bp.nodes[static_cast<u32>(node)].bind[key] = value;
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

Blueprint starterBlueprint(u32 variant) {
    Blueprint bp;
    i32 n = 0;
    // Every design rolls on two wheels under the core, both on action 1.
    addPart(bp, kCoreParent, 5, PartType::Wheel, &n);
    bind(bp, n, 0, 1);
    addPart(bp, kCoreParent, 7, PartType::Wheel, &n);
    bind(bp, n, 0, 1);
    switch (variant % 4) {
    case 0:
        addPart(bp, kCoreParent, 1, PartType::Arm, &n);
        bind(bp, n, 1, 1);
        bind(bp, n, 2, -1);
        addPart(bp, n, 0, PartType::Paddle, &n);
        break;
    case 1:
        addPart(bp, kCoreParent, 0, PartType::Spinner, &n);
        bind(bp, n, 1, 1);
        addPart(bp, kCoreParent, 3, PartType::Thruster, &n);
        bind(bp, n, 2, 1);
        break;
    case 2:
        addPart(bp, kCoreParent, 0, PartType::Piston, &n);
        bind(bp, n, 1, 1);
        addPart(bp, n, 0, PartType::Claw, &n);
        bind(bp, n, 2, 1);
        break;
    default:
        addPart(bp, kCoreParent, 2, PartType::Arm, &n);
        bind(bp, n, 1, 1);
        addPart(bp, n, 0, PartType::Anchor, &n);
        addPart(bp, kCoreParent, 4, PartType::Paddle, &n);
        bind(bp, n, 2, 1);
        break;
    }
    return bp;
}

InputFrame scriptedDriveInput(u64 tick, u32 player) {
    InputFrame f{};
    const u64 t = tick + static_cast<u64>(player) * 37u; // players are out of step
    const u64 phase = (t / 60u) % 8u;                    // one-second phases
    f.moveX = phase < 3 ? i8{100} : (phase < 5 ? i8{-100} : i8{0});
    if (t % 150u < 6u) {
        f.buttons |= kButtonJump;
    }
    f.buttons |= actionButton(static_cast<int>((t / 45u) % kActionButtonCount));
    if (phase == 6) {
        f.buttons |= kButtonPick;
    }
    return f;
}

u64 runScriptedSandbox(u64 ticks, u32 players) {
    const Tuning tuning = defaultTuning();
    Arena arena(tuning, ArenaOptions{tuning.gravity});
    buildSandboxLevel(arena);
    for (u32 p = 0; p < players; ++p) {
        spawnRig(arena.world, starterBlueprint(p), static_cast<u8>(p),
                 kSandboxSpawn + Vec2{-6.0f + 4.0f * static_cast<f32>(p), 0.0f}, kSandboxGroundY);
    }
    std::array<InputFrame, input::kMaxLocalPlayers> frames{};
    players = players < frames.size() ? players : static_cast<u32>(frames.size());
    for (u64 t = 0; t < ticks; ++t) {
        for (u32 p = 0; p < players; ++p) {
            frames[p] = scriptedDriveInput(t, p);
        }
        arena.step(std::span<const InputFrame>(frames.data(), players));
    }
    return arena.stateHash();
}

} // namespace prosthetic::game
