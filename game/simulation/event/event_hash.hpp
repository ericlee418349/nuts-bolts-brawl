#pragma once

#include "core/hash.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Adds the event's rules state (clock, contestants, ghosts and every event's singleton) to a
// state hash, in a fixed order. Nothing in an arena without an event.
void hashEventState(ecs::World& w, Fnv1a64& h);

} // namespace nuts_bolts::game
