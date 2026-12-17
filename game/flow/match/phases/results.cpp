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

void EnterResults(ecs::World& w) {
    MatchState& s = GetMatchState(w);
    const Tuning& t = GetMatchTuning(w);
    Arena& arena = *GetMatchStage(w).arena;
    RoundResult& r = s.results[s.round];
    r.contest = s.order[s.round];
    r.ranking = RankContest(arena);
    const bool hasManyPlayers = r.ranking.count > 1;
    const ContestRules& rules = GetContestRules(r.contest);
    for (u32 i = 0; i < r.ranking.count; ++i) {
        const u32 place = r.ranking.place[i];
        r.gains[r.ranking.order[i]] = hasManyPlayers && place < t.placementPoints.size()
                                          ? static_cast<u16>(t.placementPoints[place])
                                          : 0;
    }
    ForEachSeat(w, [&](MatchPlayer& mp) {
        mp.score = static_cast<u16>(mp.score + r.gains[mp.player]);
        if (const Contestant* c = FindContestant(arena.world, mp.player)) {
            mp.falls = static_cast<u16>(mp.falls + c->falls);
            mp.knockouts = static_cast<u16>(mp.knockouts + c->knockouts);
            mp.longestAir = std::max(mp.longestAir, c->longestAirSeconds);
            mp.design = c->design; // what is left of the rig is what the next build starts from
            rules.describe(*c, r.detail[mp.player].data(), r.detail[mp.player].size());
            r.notes[mp.player] = CreateDesignNote(mp.tally, *c);
        }
    });
    Fnv1a64 h;
    h.AddValue(s.hash);
    h.AddValue(arena.ComputeStateHash());
    s.hash = h.Digest();
    GetMatchStage(w).logs[s.round] =
        std::make_unique<InputLog>(std::move(ecs::GetSingleton<InputLog>(arena.world)));
    s.timer = RESULTS_SECONDS;
}

void TickResults(ecs::World& w, const ecs::TickContext& ctx) {
    MatchState& s = GetMatchState(w);
    s.timer -= ctx.dt;
    if (s.timer <= 0.0f) {
        s.nextPhase = s.round + 1u < s.rounds ? MatchPhase::Market : MatchPhase::Awards;
    }
}

void ExitResults(ecs::World& w) {
    GetMatchStage(w).arena.reset();
    ++GetMatchState(w).round;
}

} // namespace nuts_bolts::game
