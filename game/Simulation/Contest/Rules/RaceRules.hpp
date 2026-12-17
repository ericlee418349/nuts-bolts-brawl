#pragma once

#include <cstddef>

#include "Contest/ContestRules.hpp"

namespace nuts_bolts::game {

// What the races (bridge, hill) share: checkpoints, the finish line and who is ahead.

// Back to the last checkpoint reached.
SpawnPoint GetRaceRespawnPoint(ecs::World& w, const Contestant& c);
// Progress, checkpoints and finishers.
void TickRace(ecs::World& w, const ecs::TickContext& ctx);
// Everybody is past the finish line.
bool IsRaceOver(ecs::World& w);
bool IsAheadInRace(const Contestant& a, const Contestant& b);
void DescribeRace(const RaceCourse& course, const Contestant& c, char* out, std::size_t size);

} // namespace nuts_bolts::game
