#pragma once

#include <cstddef>

#include "event/events.hpp"

namespace nuts_bolts::game {

// What the races (bridge, hill) share: checkpoints, the finish line and who is ahead.

// Back to the last checkpoint reached.
SpawnPoint getRaceRespawnPoint(ecs::World& w, const Contestant& c);
// Progress, checkpoints and finishers.
void tickRace(ecs::World& w, const ecs::TickContext& ctx);
// Everybody is past the finish line.
bool isRaceOver(ecs::World& w);
bool isAheadInRace(const Contestant& a, const Contestant& b);
void describeRace(const RaceCourse& course, const Contestant& c, char* out, std::size_t size);

} // namespace nuts_bolts::game
