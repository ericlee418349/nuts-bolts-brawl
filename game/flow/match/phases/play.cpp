#include "match/phases/phases.hpp"

#include "arena/arena.hpp"
#include "arena/event_arena.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/events.hpp"
#include "match/design_note.hpp"
#include "match/feed_systems.hpp"
#include "match/highlight.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "rig/rig_components.hpp"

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
