#include "match/phases/phases.hpp"

#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"

namespace nuts_bolts::game {

void enterOutro(ecs::World& w) {
    getMatchState(w).timer = getMatchTuning(w).durations.outro;
}

void tickOutro(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = getMatchState(w);
    getMatchStage(w).arena->step(getSeatFrames(w, createNeutralFrames()));
    s.timer -= ctx.dt;
    if (s.timer <= 0.0f) {
        s.nextPhase = MatchPhase::Highlight;
    }
}

} // namespace nuts_bolts::game
