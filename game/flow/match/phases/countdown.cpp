#include "match/phases/phases.hpp"

#include "arena/event_arena.hpp"
#include "arena/replay_arena.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "match/brief.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "replay/input_log.hpp"

namespace nuts_bolts::game {

void enterCountdown(ecs::World& w) {
    MatchState& s = getMatchState(w);
    ContestSetup setup;
    setup.contest = s.order[s.round];
    setup.playerCount = ecs::getSingleton<MatchSettings>(w).playerCount;
    setup.seed = s.seed * 1000u + s.round;
    setup.mutator = getRoundMutator(s.seed, s.round, getMatchTuning(w));
    forEachSeat(w, [&](MatchPlayer& mp) { setup.designs[mp.player] = mp.design; });
    getMatchStage(w).arena = createContestArena(getMatchTuning(w), setup);
    attachInputLog(*getMatchStage(w).arena, setup, getMatchTuning(w),
                   getContestTickBudget(getMatchTuning(w)));
    s.timer = getMatchTuning(w).durations.countdown;
}

void tickCountdown(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = getMatchState(w);
    getMatchStage(w).arena->step(getSeatFrames(w, createNeutralFrames()));
    s.timer -= ctx.dt;
    if (s.timer <= 0.0f) {
        s.nextPhase = MatchPhase::Play;
    }
}

} // namespace nuts_bolts::game
