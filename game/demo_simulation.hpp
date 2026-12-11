#pragma once

#include <array>
#include <span>

#include "core/input_frame.hpp"
#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "input/input_components.hpp"

namespace prosthetic::game {

// The M0 demo simulation: drifting entities plus one entity per local player, in a square
// arena that wraps around. Stands in for the real match until the physics milestone.

struct Pos {
    Vec2 value;
};
struct Vel {
    Vec2 value;
};

inline constexpr u32 kPlayers = input::kMaxLocalPlayers;
inline constexpr f64 kTickSeconds = 1.0 / 60.0;
inline constexpr int kDemoEntityCount = 256;
// Entities live in the square [-kArenaHalf, kArenaHalf)^2 and wrap around its edges.
inline constexpr f32 kArenaHalf = 100.0f;

// World and Scheduler for the demo. Entities come from Pcg32(2026, 12), drawing per entity
// in this order: pos.x, pos.y, vel.x, vel.y. Positions are uniform in [-100, 100) and
// velocities uniform in [-10, 10) (world units and units per second). One PlayerInput entity
// per local player starts on a horizontal line through the arena centre.
struct DemoSimulation {
    ecs::World world;
    ecs::Scheduler scheduler;

    DemoSimulation();
    void runTick(u64 tick, std::span<const InputFrame> inputs);
    // Hashes every Pos in query iteration order.
    u64 hashPositions();
};

// Scripted input for runs without a human (headless and --screenshot): player 0 steers
// through the eight directions, changing every 30 ticks, and holds jump in alternate 45-tick
// windows. A pure function of the tick, so these runs stay reproducible.
std::array<InputFrame, kPlayers> scriptedInput(u64 tick);

} // namespace prosthetic::game
