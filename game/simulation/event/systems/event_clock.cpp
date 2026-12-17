#include "event/event_systems.hpp"

#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

void updateContestClockSystem(ecs::World& w, const ecs::TickContext& ctx) {
    ContestClock& clock = getContestClock(w);
    if (clock.isStarted == 0) {
        return;
    }
    clock.time += ctx.dt;
    if (clock.isEnded == 0 && (clock.time >= getContestTimeLimit(getActiveTuning(w), clock) ||
                               getContestRules(clock.contest).isOver(w))) {
        clock.isEnded = 1;
    }
}

} // namespace nuts_bolts::game
