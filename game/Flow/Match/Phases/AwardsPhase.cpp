#include "Match/Phases/MatchPhases.hpp"

#include <algorithm>
#include <array>

#include "Contest/ContestComponents.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Match/Awards.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchComponents.hpp"
#include "Match/MatchRequests.hpp"

namespace nuts_bolts::game {

void EnterAwards(ecs::World& w) {
    const MatchState& s = GetMatchState(w);
    std::array<AwardStats, MAX_CONTESTANTS> stats{};
    std::array<u16, MAX_CONTESTANTS> scores{};
    ForEachSeat(w, [&](MatchPlayer& mp) {
        AwardStats& a = stats[mp.player];
        a.breaks = mp.breaks;
        a.falls = mp.falls;
        a.knockouts = mp.knockouts;
        a.ghostDrops = mp.ghostDrops;
        a.longestAir = mp.longestAir;
        scores[mp.player] = mp.score;
    });
    // Awards come after the last contest, so every round has been played (the round counter
    // stays on the last one).
    for (u32 r = 0; r < s.rounds && r < MAX_ROUNDS; ++r) {
        const RoundResult& res = s.results[r];
        for (u32 i = 0; i < res.ranking.count && res.ranking.count > 1; ++i) {
            if (res.ranking.place[i] == 0) { // a shared first place is a win for each
                ++stats[res.ranking.order[i]].wins;
            }
        }
    }
    AwardState& a = ecs::GetSingleton<AwardState>(w);
    a = ComputeAwards(stats, scores, ecs::GetSingleton<MatchSettings>(w).playerCount);
    a.timer = static_cast<f32>(a.count) * AWARD_REVEAL_SECONDS + AWARD_HOLD_SECONDS;
    if (a.count == 0) {
        GetMatchState(w).nextPhase = MatchPhase::Final;
    }
}

void TickAwards(ecs::World& w, const ecs::TickContext& ctx) {
    AwardState& a = ecs::GetSingleton<AwardState>(w);
    a.time += ctx.dt;
    a.timer -= ctx.dt;
    // Continue shows every title at once; again, once they are all up, moves on.
    for (const MatchRequest& request : GetRequests(w)) {
        if (request.type != MatchRequestType::Continue || GetPeopleMask(w) == 0) {
            continue;
        }
        const f32 allShown = static_cast<f32>(a.count) * AWARD_REVEAL_SECONDS;
        if (a.time < allShown) {
            a.time = allShown;
            a.timer = std::min(a.timer, AWARD_HOLD_SECONDS);
        } else {
            a.timer = 0.0f;
        }
    }
    if (a.timer <= 0.0f) {
        GetMatchState(w).nextPhase = MatchPhase::Final;
    }
}

void ExitAwards(ecs::World& w) {
    const AwardState& a = ecs::GetSingleton<AwardState>(w);
    const f32 points = GetMatchTuning(w).awardPoints;
    for (u32 i = 0; i < a.count; ++i) {
        if (MatchPlayer* mp = FindPlayer(w, a.awards[i].player)) {
            mp->score = static_cast<u16>(mp->score + static_cast<u16>(points));
        }
    }
}

} // namespace nuts_bolts::game
