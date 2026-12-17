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

void playEnter(ecs::World& w) {
    HighlightReel& reel = ecs::singleton<HighlightReel>(w);
    reel.count = 0;
    forSeats(w, [](MatchPlayer& mp) { mp.tally = PartTally{}; });
    startEvent(*matchStage(w).arena);
    matchState(w).timer = matchTuning(w).durations.event;
}

void playTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = matchState(w);
    Arena& arena = *matchStage(w).arena;
    arena.step(seatsOf(w, playFrames(w, ctx)));
    readArenaEvents(w, arena.world);
    // The simulation decides when the event ends (so replays end on the same tick); the match
    // only shows the time left and moves on.
    const EventClock& clock = eventClock(arena.world);
    s.timer = eventTimeLimit(ecs::singleton<ActiveTuning>(arena.world).value, clock) - clock.time;
    if (eventEnded(arena)) {
        s.next = MatchPhase::Outro;
    }
}

} // namespace nuts_bolts::game
