#include "match/match.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "bot/bot.hpp"
#include "ecs/singleton.hpp"
#include "event/event_components.hpp"
#include "match/awards.hpp"
#include "match/bot_seats.hpp"
#include "match/match_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

MatchSummary runHeadlessMatch(const Tuning& tuning, u64 seed, BotType bots) {
    MatchOptions options;
    options.seed = seed;
    options.isBotsOnly = true;
    options.bots = bots;
    MatchFlow match(tuning, options);
    constexpr f64 kStuckSeconds = 30.0 * 60.0; // a match that runs 30 minutes is stuck
    const u64 tickLimit = static_cast<u64>(kStuckSeconds * static_cast<f64>(tuning.physics.tickHz));
    while (match.state().phase != MatchPhase::Final && match.tick < tickLimit) {
        match.step({});
    }
    MatchSummary out;
    out.hasTimedOut = match.state().phase != MatchPhase::Final;
    for (u32 p = 0; p < match.playerCount(); ++p) {
        out.scores[p] = match.getPlayer(p).score;
    }
    out.order = match.state().order;
    out.rounds = match.state().round;
    out.hash = match.state().hash;
    out.ticks = match.tick;
    out.logs = std::move(match.stage().logs);
    const AwardState& given = ecs::getSingleton<AwardState>(match.world);
    out.awards = given.count;
    std::copy(given.awards.begin(), given.awards.begin() + given.count, out.titles.begin());
    std::array<u16, kMaxContestants> running{};
    for (u32 r = 0; r < out.rounds; ++r) {
        const RoundResult& res = match.state().results[r];
        for (u32 p = 0; p < kMaxContestants; ++p) {
            out.placed += res.gains[p];
            running[p] = static_cast<u16>(running[p] + res.gains[p]);
        }
        out.scoreAfter[r] = running;
        out.budget[r] = res.budget;
        out.spent[r] = res.spent;
    }
    for (u32 p = 0; p < kMaxContestants; ++p) {
        out.pool[p] = static_cast<u8>(getBotDeal(match.state(), static_cast<u8>(p)));
    }
    return out;
}

} // namespace nuts_bolts::game
