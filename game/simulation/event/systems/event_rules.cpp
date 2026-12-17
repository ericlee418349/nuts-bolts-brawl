#include "event/event_systems.hpp"

#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

void evaluateContestRulesSystem(ecs::World& w, const ecs::TickContext& ctx) {
    getContestRules(getContestClock(w).contest).tick(w, ctx);
    w.query<Contestant>().each([&](ecs::Entity, Contestant& c) {
        if (const RigDesign* d = w.isAlive(c.rig) ? w.get<RigDesign>(c.rig) : nullptr) {
            c.design = d->blueprint;
        }
    });
}

} // namespace nuts_bolts::game
