#include "match/phases/phases.hpp"

#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"

namespace nuts_bolts::game {

void outroEnter(ecs::World& w) {
    matchState(w).timer = matchTuning(w).durations.outro;
}

void outroTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = matchState(w);
    matchStage(w).arena->step(seatsOf(w, neutralFrames()));
    s.timer -= ctx.dt;
    if (s.timer <= 0.0f) {
        s.next = MatchPhase::Highlight;
    }
}

} // namespace nuts_bolts::game
