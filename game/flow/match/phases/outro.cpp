#include "match/phases/phases.hpp"

#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"

namespace nuts_bolts::game {

void EnterOutro(ecs::World& w) {
    GetMatchState(w).timer = GetMatchTuning(w).durations.outro;
}

void TickOutro(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = GetMatchState(w);
    GetMatchStage(w).arena->Step(GetSeatFrames(w, CreateNeutralFrames()));
    s.timer -= ctx.dt;
    if (s.timer <= 0.0f) {
        s.nextPhase = MatchPhase::Highlight;
    }
}

} // namespace nuts_bolts::game
