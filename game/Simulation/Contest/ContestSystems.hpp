#pragma once

#include "Ecs/Scheduler.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Contest systems, by phase; Arena/SimulationStartup.cpp gives them their order. UpdateGhostSystem is in
// Contest/Ghosts.hpp.

// PreSim: moves the kinematic hazards to where they are next tick.
void MoveHazardSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim: the sumo ring's lips glide in as it shrinks (pushing rigs inwards, never into them).
void MoveSumoLipSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules: the contest's tick, then current designs follow the rigs.
void EvaluateContestRulesSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules: falls (with knockout credit), elimination and respawns.
void UpdateContestantLifeSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules, last: advances the contest clock.
void UpdateContestClockSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim, only with the wind mutator: pushes every dynamic body sideways in gusts.
void ApplyWindSystem(ecs::World& w, const ecs::TickContext& ctx);

} // namespace nuts_bolts::game
