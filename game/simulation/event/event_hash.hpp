#pragma once

#include "core/hash.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Adds the contest's rules state (clock, contestants, ghosts and every contest's singleton) to a
// state hash, in a fixed order. Nothing in an arena without a contest.
void HashContestState(ecs::World& w, Fnv1a64& h);

} // namespace nuts_bolts::game
