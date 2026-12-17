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

void countdownEnter(ecs::World& w) {
    MatchState& s = matchState(w);
    EventSetup setup;
    setup.id = s.order[s.round];
    setup.players = ecs::singleton<MatchSettings>(w).players;
    setup.seed = s.seed * 1000u + s.round;
    setup.mutator = roundMutator(s.seed, s.round, matchTuning(w));
    forSeats(w, [&](MatchPlayer& mp) { setup.designs[mp.player] = mp.design; });
    matchStage(w).arena = createEventArena(matchTuning(w), setup);
    attachInputLog(*matchStage(w).arena, setup, matchTuning(w), eventTickBudget(matchTuning(w)));
    s.timer = matchTuning(w).durations.countdown;
}

void countdownTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = matchState(w);
    matchStage(w).arena->step(seatsOf(w, neutralFrames()));
    s.timer -= ctx.dt;
    if (s.timer <= 0.0f) {
        s.next = MatchPhase::Play;
    }
}

} // namespace nuts_bolts::game
