#include "Contest/ContestSystems.hpp"

#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/World.hpp"
#include "Rig/RigComponents.hpp"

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
