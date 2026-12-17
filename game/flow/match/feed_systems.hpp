#pragma once

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Play, after the arena's tick: every reader of the arena's events takes what it needs from them
// into the match World (feeds, tallies, highlight moments). The arena is only read.
void readArenaEvents(ecs::World& match, ecs::World& arena);

} // namespace nuts_bolts::game
