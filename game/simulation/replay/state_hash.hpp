#pragma once

#include "core/types.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Hash of an arena World after a tick: every Pose in query order, Box2D's own state hash, the
// contest's rules state (clock, contestants, ghosts, ring and heist) and the rigs' timers.
// Recordings store one per tick, so the order is part of the input log format.
u64 ComputeSimulationHash(ecs::World& w);

} // namespace nuts_bolts::game
