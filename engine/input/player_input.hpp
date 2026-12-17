#pragma once

#include "core/input_frame.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::input {

// Simulation-side input component. A simulated entity controlled by player `player` carries
// one; ReadPlayerInputSystem fills it from TickContext::inputs every tick, so gameplay
// systems read input like any other component and never touch devices or the tick context.
// Keeping last tick's frame makes edge detection (nuts_bolts::pressed) a pure component read.
struct PlayerInput {
    u8 player;
    InputFrame current;
    InputFrame previous;
};

// Phase::Input system for the simulation World: previous = current, current = ctx.GetInput(player).
// Players without an input this tick read a neutral frame.
void ReadPlayerInputSystem(ecs::World& w, const ecs::TickContext& ctx);

} // namespace nuts_bolts::input
