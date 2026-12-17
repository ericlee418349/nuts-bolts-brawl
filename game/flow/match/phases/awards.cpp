#include "match/phases/phases.hpp"

#include <algorithm>
#include <array>

#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "match/awards.hpp"
#include "match/commands.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"

namespace nuts_bolts::game {

void awardsEnter(ecs::World& w) {
    const MatchState& s = matchState(w);
    std::array<AwardStats, kMaxContestants> stats{};
    std::array<u16, kMaxContestants> scores{};
    forSeats(w, [&](MatchPlayer& mp) {
        AwardStats& a = stats[mp.player];
        a.breaks = mp.breaks;
        a.falls = mp.falls;
        a.kos = mp.kos;
        a.ghostDrops = mp.ghostDrops;
        a.longestAir = mp.longestAir;
        scores[mp.player] = mp.score;
    });
    // Awards come after the last event, so every round has been played (the round counter
    // stays on the last one).
    for (u32 r = 0; r < s.rounds && r < kMaxRounds; ++r) {
        const RoundResult& res = s.results[r];
        for (u32 i = 0; i < res.ranking.count && res.ranking.count > 1; ++i) {
            if (res.ranking.place[i] == 0) { // a shared first place is a win for each
                ++stats[res.ranking.order[i]].wins;
            }
        }
    }
    AwardState& a = ecs::singleton<AwardState>(w);
    a = computeAwards(stats, scores, ecs::singleton<MatchSettings>(w).players);
    a.timer = static_cast<f32>(a.count) * kAwardRevealSeconds + kAwardHoldSeconds;
    if (a.count == 0) {
        matchState(w).next = MatchPhase::Final;
    }
}

void awardsTick(ecs::World& w, const ecs::TickContext& ctx) {
    AwardState& a = ecs::singleton<AwardState>(w);
    a.time += ctx.dt;
    a.timer -= ctx.dt;
    // Continue shows every title at once; again, once they are all up, moves on.
    for (const MatchCommand& c : commandsOf(w)) {
        if (c.kind != MatchCommandKind::Continue || peopleMask(w) == 0) {
            continue;
        }
        const f32 allShown = static_cast<f32>(a.count) * kAwardRevealSeconds;
        if (a.time < allShown) {
            a.time = allShown;
            a.timer = std::min(a.timer, kAwardHoldSeconds);
        } else {
            a.timer = 0.0f;
        }
    }
    if (a.timer <= 0.0f) {
        matchState(w).next = MatchPhase::Final;
    }
}

void awardsExit(ecs::World& w) {
    const AwardState& a = ecs::singleton<AwardState>(w);
    const f32 points = matchTuning(w).awardPoints;
    for (u32 i = 0; i < a.count; ++i) {
        if (MatchPlayer* mp = findPlayer(w, a.awards[i].player)) {
            mp->score = static_cast<u16>(mp->score + static_cast<u16>(points));
        }
    }
}

} // namespace nuts_bolts::game
