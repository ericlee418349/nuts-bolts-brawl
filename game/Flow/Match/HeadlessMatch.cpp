#include "Match/MatchFlow.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "Bot/BotBrain.hpp"
#include "Contest/ContestComponents.hpp"
#include "Ecs/Singleton.hpp"
#include "Match/Awards.hpp"
#include "Match/BotSeats.hpp"
#include "Match/MatchComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

MatchSummary RunHeadlessMatch(const Tuning& tuning, u64 seed, BotType bots) {
    MatchOptions options;
    options.seed = seed;
    options.isBotsOnly = true;
    options.bots = bots;
    MatchFlow match(tuning, options);
    constexpr f64 STUCK_SECONDS = 30.0 * 60.0; // a match that runs 30 minutes is stuck
    const u64 tickLimit = static_cast<u64>(STUCK_SECONDS * static_cast<f64>(tuning.physics.tickHz));
    while (match.State().phase != MatchPhase::Final && match.tick < tickLimit) {
        match.Step({});
    }
    MatchSummary out;
    out.hasTimedOut = match.State().phase != MatchPhase::Final;
    for (u32 p = 0; p < match.PlayerCount(); ++p) {
        out.scores[p] = match.GetPlayer(p).score;
    }
    out.order = match.State().order;
    out.rounds = match.State().round;
    out.hash = match.State().hash;
    out.ticks = match.tick;
    out.logs = std::move(match.Stage().logs);
    const AwardState& given = ecs::GetSingleton<AwardState>(match.world);
    out.awards = given.count;
    std::copy(given.awards.begin(), given.awards.begin() + given.count, out.titles.begin());
    std::array<u16, MAX_CONTESTANTS> running{};
    for (u32 r = 0; r < out.rounds; ++r) {
        const RoundResult& res = match.State().results[r];
        for (u32 p = 0; p < MAX_CONTESTANTS; ++p) {
            out.placed += res.gains[p];
            running[p] = static_cast<u16>(running[p] + res.gains[p]);
        }
        out.scoreAfter[r] = running;
        out.budget[r] = res.budget;
        out.spent[r] = res.spent;
    }
    for (u32 p = 0; p < MAX_CONTESTANTS; ++p) {
        out.pool[p] = static_cast<u8>(GetBotDeal(match.State(), static_cast<u8>(p)));
    }
    return out;
}

} // namespace nuts_bolts::game
