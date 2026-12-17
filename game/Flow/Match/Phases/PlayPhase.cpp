#include "Match/Phases/MatchPhases.hpp"

#include "Arena/Arena.hpp"
#include "Arena/ContestArena.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Match/ArenaEventReaders.hpp"
#include "Match/DesignNote.hpp"
#include "Match/HighlightReel.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchComponents.hpp"
#include "Rig/RigComponents.hpp"

namespace nuts_bolts::game {

void EnterPlay(ecs::World& w) {
    HighlightReel& reel = ecs::GetSingleton<HighlightReel>(w);
    reel.count = 0;
    ForEachSeat(w, [](MatchPlayer& mp) { mp.tally = PartTally{}; });
    StartContest(*GetMatchStage(w).arena);
    GetMatchState(w).timer = GetMatchTuning(w).durations.event;
}

void TickPlay(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = GetMatchState(w);
    Arena& arena = *GetMatchStage(w).arena;
    arena.Step(GetSeatFrames(w, CreatePlayFrames(w, ctx)));
    ReadArenaEvents(w, arena.world);
    // The simulation decides when the contest ends (so replays end on the same tick); the match
    // only shows the time left and moves on.
    const ContestClock& clock = GetContestClock(arena.world);
    s.timer = GetContestTimeLimit(ecs::GetSingleton<ActiveTuning>(arena.world).value, clock) - clock.time;
    if (HasContestEnded(arena)) {
        s.nextPhase = MatchPhase::Outro;
    }
}

} // namespace nuts_bolts::game
