#include "Contest/ContestEvents.hpp"

#include "Ecs/World.hpp"

namespace nuts_bolts::game {

void RegisterContestEvents(ecs::World& events) {
    events.RegisterComponent<FallEvent>("FallEvent");
    events.RegisterComponent<EliminatedEvent>("EliminatedEvent");
    events.RegisterComponent<RespawnEvent>("RespawnEvent");
    events.RegisterComponent<FinishEvent>("FinishEvent");
    events.RegisterComponent<GoalEvent>("GoalEvent");
    events.RegisterComponent<OwnGoalEvent>("OwnGoalEvent");
    events.RegisterComponent<GhostDropEvent>("GhostDropEvent");
}

} // namespace nuts_bolts::game
