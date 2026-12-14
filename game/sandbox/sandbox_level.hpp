#pragma once

#include "blueprint/blueprint.hpp"
#include "core/input_frame.hpp"
#include "core/types.hpp"
#include "sandbox/arena.hpp"

namespace nuts_bolts::game {

// The test-drive level of the build bench: a wide floor, a ramp, a step and two loose crates
// to push and hit. Rigs spawn at kSandboxSpawn.
inline constexpr Vec2 kSandboxSpawn{0.0f, 0.0f};
inline constexpr f32 kSandboxGroundY = 0.0f;

void buildSandboxLevel(Arena& arena);

// Ready-made designs (variant % 4): used for scripted runs and as starting points.
Blueprint starterBlueprint(u32 variant);

// A fixed input script for player 0 that rolls, jumps and works every action key.
// A pure function of the tick, so headless runs hash the same everywhere.
InputFrame scriptedDriveInput(u64 tick, u32 player);

// Runs the sandbox with the starter rig of every player and the input script for ticks ticks
// on the built-in tuning; returns Arena::stateHash(). Used by --headless-ticks.
u64 runScriptedSandbox(u64 ticks, u32 players);

} // namespace nuts_bolts::game
