#include "Match/Phases/MatchPhases.hpp"

#include "Ecs/Scheduler.hpp"
#include "Ecs/World.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchComponents.hpp"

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
