#include "match/phases/phases.hpp"

#include <algorithm>
#include <memory>
#include <utility>

#include "arena/arena.hpp"
#include "arena/event_arena.hpp"
#include "core/hash.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "match/design_note.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "replay/replay_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

void resultsEnter(ecs::World& w) {
    MatchState& s = matchState(w);
    const Tuning& t = matchTuning(w);
    Arena& arena = *matchStage(w).arena;
    RoundResult& r = s.results[s.round];
    r.id = s.order[s.round];
    r.ranking = rankEvent(arena);
    const bool multi = r.ranking.count > 1;
    const EventRules& rules = eventRules(r.id);
    for (u32 i = 0; i < r.ranking.count; ++i) {
        const u32 place = r.ranking.place[i];
        r.gains[r.ranking.order[i]] =
            multi && place < t.placementPoints.size() ? static_cast<u16>(t.placementPoints[place]) : 0;
    }
    forSeats(w, [&](MatchPlayer& mp) {
        mp.score = static_cast<u16>(mp.score + r.gains[mp.player]);
        if (const Contestant* c = findContestant(arena.world, mp.player)) {
            mp.falls = static_cast<u16>(mp.falls + c->falls);
            mp.kos = static_cast<u16>(mp.kos + c->knockouts);
            mp.longestAir = std::max(mp.longestAir, c->longestAir);
            mp.design = c->design; // what is left of the rig is what the next build starts from
            rules.describe(*c, r.detail[mp.player].data(), r.detail[mp.player].size());
            r.notes[mp.player] = designNote(mp.tally, *c);
        }
    });
    Fnv1a64 h;
    h.value(s.hash);
    h.value(arena.stateHash());
    s.hash = h.digest();
    matchStage(w).logs[s.round] =
        std::make_unique<InputLog>(std::move(ecs::singleton<InputLog>(arena.world)));
    s.timer = kResultsSeconds;
}

void resultsTick(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = matchState(w);
    s.timer -= ctx.dt;
    if (s.timer <= 0.0f) {
        s.next = s.round + 1u < s.rounds ? MatchPhase::Market : MatchPhase::Awards;
    }
}

void resultsExit(ecs::World& w) {
    matchStage(w).arena.reset();
    ++matchState(w).round;
}

} // namespace nuts_bolts::game
