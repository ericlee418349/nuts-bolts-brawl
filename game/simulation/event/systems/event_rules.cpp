#include "event/event_systems.hpp"

#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

void EvaluateContestRulesSystem(ecs::World& w, const ecs::TickContext& ctx) {
    GetContestRules(GetContestClock(w).contest).tick(w, ctx);
    w.Query<Contestant>().Each([&](ecs::Entity, Contestant& c) {
        if (const RigDesign* d = w.IsAlive(c.rig) ? w.Get<RigDesign>(c.rig) : nullptr) {
            c.design = d->blueprint;
        }
    });
}

} // namespace nuts_bolts::game
