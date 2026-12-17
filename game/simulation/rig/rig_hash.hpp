#pragma once

#include "core/hash.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Adds every rig's timers and meters to a state hash, in a fixed order.
void hashRigState(ecs::World& w, Fnv1a64& h);

} // namespace nuts_bolts::game
