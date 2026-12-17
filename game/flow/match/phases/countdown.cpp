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

void EnterCountdown(ecs::World& w) {
    MatchState& s = GetMatchState(w);
    ContestSetup setup;
    setup.contest = s.order[s.round];
    setup.playerCount = ecs::GetSingleton<MatchSettings>(w).playerCount;
    setup.seed = s.seed * 1000u + s.round;
    setup.mutator = GetRoundMutator(s.seed, s.round, GetMatchTuning(w));
    ForEachSeat(w, [&](MatchPlayer& mp) { setup.designs[mp.player] = mp.design; });
    GetMatchStage(w).arena = CreateContestArena(GetMatchTuning(w), setup);
    AttachInputLog(*GetMatchStage(w).arena, setup, GetMatchTuning(w),
                   GetContestTickBudget(GetMatchTuning(w)));
    s.timer = GetMatchTuning(w).durations.countdown;
}

void TickCountdown(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = GetMatchState(w);
    GetMatchStage(w).arena->Step(GetSeatFrames(w, CreateNeutralFrames()));
    s.timer -= ctx.dt;
    if (s.timer <= 0.0f) {
        s.nextPhase = MatchPhase::Play;
    }
}

} // namespace nuts_bolts::game
