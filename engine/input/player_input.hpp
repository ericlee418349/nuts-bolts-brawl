#pragma once

#include "core/input_frame.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"

namespace prosthetic::ecs {
class World;
}

namespace prosthetic::input {

// Simulation-side input component. A simulated entity controlled by player `player` carries
// one; readPlayerInputSystem fills it from TickContext::inputs every tick, so gameplay
// systems read input like any other component and never touch devices or the tick context.
// Keeping last tick's frame makes edge detection (prosthetic::pressed) a pure component read.
struct PlayerInput {
    u8 player;
    InputFrame now;
    InputFrame prev;
};

// Phase::Input system for the simulation World: prev = now, now = ctx.input(player).
// Players without an input this tick read a neutral frame.
void readPlayerInputSystem(ecs::World& w, const ecs::TickContext& ctx);

} // namespace prosthetic::input
