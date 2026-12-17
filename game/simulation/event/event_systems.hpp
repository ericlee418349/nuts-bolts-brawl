#pragma once

#include "ecs/scheduler.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Contest systems, by phase; arena/simulation_startup.cpp gives them their order. updateGhostSystem is in
// event/ghosts.hpp.

// PreSim: moves the kinematic hazards to where they are next tick.
void moveHazardSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim: the sumo ring's lips glide in as it shrinks (pushing rigs inwards, never into them).
void moveSumoLipSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules: the contest's tick, then current designs follow the rigs.
void evaluateContestRulesSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules: falls (with knockout credit), elimination and respawns.
void updateContestantLifeSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules, last: advances the contest clock.
void updateContestClockSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim, only with the wind mutator: pushes every dynamic body sideways in gusts.
void applyWindSystem(ecs::World& w, const ecs::TickContext& ctx);

} // namespace nuts_bolts::game
