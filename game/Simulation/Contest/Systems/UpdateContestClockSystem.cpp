#include "Contest/ContestSystems.hpp"

#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/World.hpp"
#include "Rig/RigUtil.hpp"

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
