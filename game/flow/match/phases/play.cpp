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

void enterPlay(ecs::World& w) {
    HighlightReel& reel = ecs::getSingleton<HighlightReel>(w);
    reel.count = 0;
    forEachSeat(w, [](MatchPlayer& mp) { mp.tally = PartTally{}; });
    startContest(*getMatchStage(w).arena);
    getMatchState(w).timer = getMatchTuning(w).durations.event;
}

void tickPlay(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = getMatchState(w);
    Arena& arena = *getMatchStage(w).arena;
    arena.step(getSeatFrames(w, createPlayFrames(w, ctx)));
    readArenaEvents(w, arena.world);
    // The simulation decides when the contest ends (so replays end on the same tick); the match
    // only shows the time left and moves on.
    const ContestClock& clock = getContestClock(arena.world);
    s.timer = getContestTimeLimit(ecs::getSingleton<ActiveTuning>(arena.world).value, clock) - clock.time;
    if (hasContestEnded(arena)) {
        s.nextPhase = MatchPhase::Outro;
    }
}

} // namespace nuts_bolts::game
