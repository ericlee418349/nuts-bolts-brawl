#include "event/event_systems.hpp"

#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

void eventClockSystem(ecs::World& w, const ecs::TickContext& ctx) {
    EventClock& clock = eventClock(w);
    if (clock.started == 0) {
        return;
    }
    clock.time += ctx.dt;
    if (clock.ended == 0 &&
        (clock.time >= eventTimeLimit(activeTuning(w), clock) || eventRules(clock.id).isOver(w))) {
        clock.ended = 1;
    }
}

} // namespace nuts_bolts::game
