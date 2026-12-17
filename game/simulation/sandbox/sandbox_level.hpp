#pragma once

#include "arena/arena.hpp"
#include "core/input_frame.hpp"
#include "core/types.hpp"

namespace nuts_bolts::game {

// The test-drive level of the build bench: a wide floor, a ramp, a step and two loose crates
// to push and hit. Rigs spawn at SANDBOX_SPAWN.
inline constexpr Vec2 SANDBOX_SPAWN{0.0f, 0.0f};
inline constexpr f32 SANDBOX_GROUND_Y = 0.0f;

void BuildSandboxLevel(Arena& arena);

// A fixed input script for player 0 that rolls, jumps and works every action key.
// A pure function of the tick, so headless runs hash the same everywhere.
InputFrame CreateScriptedDriveInput(u64 tick, u32 player);

// Runs the sandbox with the starter rig of every player and the input script for ticks ticks
// on the built-in tuning; returns Arena::ComputeStateHash(). Used by --headless-ticks.
u64 RunScriptedSandbox(u64 ticks, u32 playerCount);

} // namespace nuts_bolts::game
