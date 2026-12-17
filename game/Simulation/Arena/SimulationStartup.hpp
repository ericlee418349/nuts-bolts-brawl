#pragma once

#include "Arena/Arena.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/World.hpp"

namespace nuts_bolts::game {

// Puts the simulation together from its modules: the one place that knows every component and
// the whole order of a tick. Modules only offer their systems; none of them adds itself.

// Registers every simulation component in a fixed order (ids must not depend on which
// translation unit runs first, or on which arena was made first).
void RegisterSimulationComponents(ecs::World& w);

// Registers every event type of the simulation in an event World.
void RegisterSimulationEvents(ecs::World& events);

// Adds the systems of one tick, in order.
void AddSimulationSystems(ecs::Scheduler& s, const ArenaOptions& options);

// Adds the Record phase: the input log of an arena that keeps one (AttachInputLog).
void AddRecordSystems(ecs::Scheduler& s);

} // namespace nuts_bolts::game
