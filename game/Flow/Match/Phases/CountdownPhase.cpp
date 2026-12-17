#include "Match/Phases/MatchPhases.hpp"

#include "Arena/ContestArena.hpp"
#include "Arena/ReplayArena.hpp"
#include "Contest/ContestComponents.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Match/BriefOptions.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchComponents.hpp"
#include "Replay/InputLog.hpp"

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
