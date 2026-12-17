#include "event/event_systems.hpp"

#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

void UpdateContestClockSystem(ecs::World& w, const ecs::TickContext& ctx) {
    ContestClock& clock = GetContestClock(w);
    if (clock.isStarted == 0) {
        return;
    }
    clock.time += ctx.dt;
    if (clock.isEnded == 0 && (clock.time >= GetContestTimeLimit(GetActiveTuning(w), clock) ||
                               GetContestRules(clock.contest).isOver(w))) {
        clock.isEnded = 1;
    }
}

} // namespace nuts_bolts::game
