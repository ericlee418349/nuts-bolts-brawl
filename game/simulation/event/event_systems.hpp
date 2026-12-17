#pragma once

#include "ecs/scheduler.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Event systems, by phase; arena/simulation_startup.cpp gives them their order. ghostSystem is in
// event/ghosts.hpp.

// PreSim: moves the kinematic hazards to where they are next tick.
void hazardMotionSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim: the sumo ring's lips glide in as it shrinks (pushing rigs inwards, never into them).
void sumoLipSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules: the event's tick, then current designs follow the rigs.
void eventRulesSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules: falls (with knockout credit), elimination and respawns.
void eventLifeSystem(ecs::World& w, const ecs::TickContext& ctx);
// Rules, last: advances the event clock.
void eventClockSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim, only with the wind mutator: pushes every dynamic body sideways in gusts.
void windSystem(ecs::World& w, const ecs::TickContext& ctx);

} // namespace nuts_bolts::game
