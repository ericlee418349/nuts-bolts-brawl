#include "match/phases/phases.hpp"

#include <algorithm>
#include <array>

#include "blueprint/blueprint.hpp"
#include "bot/bot.hpp"
#include "core/rng.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "match/highlight.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

void enterLobby(ecs::World& w) {
    MatchState& s = getMatchState(w);
    const Tuning& t = getMatchTuning(w);
    s.round = 0;
    s.hash = 0;
    s.results = {};
    // A fresh contest order every match.
    Pcg32 rng(s.seed, 0x6f72646572ull);
    std::array<ContestType, kContestCount> pool{ContestType::Bridge, ContestType::Ring, ContestType::Heist,
                                                ContestType::Sumo, ContestType::Hill};
    for (u32 i = kContestCount - 1; i > 0; --i) {
        std::swap(pool[i], pool[rng.nextBelow(i + 1)]);
    }
    std::copy(pool.begin(), pool.begin() + s.rounds, s.order.begin());
    forEachSeat(w, [&](MatchPlayer& mp) {
        mp.design = Blueprint{};
        mp.budget = t.budget.initial;
        mp.poolUse = {};
        mp.score = 0;
        mp.isReady = 0;
        mp.coupon = PartType::Count;
        mp.breaks = 0;
        mp.falls = 0;
        mp.knockouts = 0;
        mp.ghostDrops = 0;
        mp.longestAir = 0.0f;
        mp.isHuman = s.isBotsOnly == 0 && mp.player < s.peopleCount ? 1 : 0;
    });
    s.screenSeat = kHumanSeat;
    s.nextPhase = MatchPhase::Brief; // nothing to wait for: the lobby only resets
}

void tickLobby(ecs::World&, const ecs::TickContext&) {}

void exitLobby(ecs::World& w) {
    ecs::getSingleton<HighlightReel>(w).lastMoment = HighlightMoment{}; // a new match repeats nothing
    const MatchState& s = getMatchState(w);
    std::array<ecs::Entity, kMaxContestants> seats{};
    u32 n = 0;
    w.query<MatchPlayer>().each([&](ecs::Entity e, MatchPlayer&) { seats[n++] = e; });
    for (u32 i = 0; i < n; ++i) {
        const MatchPlayer& mp = *w.get<MatchPlayer>(seats[i]);
        const bool isBot = mp.isHuman == 0;
        if (isBot && !w.has<BotBrain>(seats[i])) {
            BotBrain brain = makeBot(s.botType, mp.player, s.seed);
            brain.persona = getSeatPersona(mp.player); // the match's computers have characters
            w.add<BotBrain>(seats[i], brain);
        } else if (!isBot && w.has<BotBrain>(seats[i])) {
            w.remove<BotBrain>(seats[i]);
        }
    }
}

} // namespace nuts_bolts::game
