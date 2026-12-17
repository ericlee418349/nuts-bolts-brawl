#include "Match/Phases/MatchPhases.hpp"

#include <algorithm>
#include <array>

#include "Blueprint/Blueprint.hpp"
#include "Bot/BotBrain.hpp"
#include "Contest/ContestComponents.hpp"
#include "Core/Rng.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Match/HighlightReel.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

void EnterLobby(ecs::World& w) {
    MatchState& s = GetMatchState(w);
    const Tuning& t = GetMatchTuning(w);
    s.round = 0;
    s.hash = 0;
    s.results = {};
    // A fresh contest order every match.
    Pcg32 rng(s.seed, 0x6f72646572ull);
    std::array<ContestType, CONTEST_COUNT> pool{ContestType::Bridge, ContestType::Ring, ContestType::Heist,
                                                ContestType::Sumo, ContestType::Hill};
    for (u32 i = CONTEST_COUNT - 1; i > 0; --i) {
        std::swap(pool[i], pool[rng.NextBelow(i + 1)]);
    }
    std::copy(pool.begin(), pool.begin() + s.rounds, s.order.begin());
    ForEachSeat(w, [&](MatchPlayer& mp) {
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
    s.screenSeat = HUMAN_SEAT;
    s.nextPhase = MatchPhase::Brief; // nothing to wait for: the lobby only resets
}

void TickLobby(ecs::World&, const ecs::TickContext&) {}

void ExitLobby(ecs::World& w) {
    ecs::GetSingleton<HighlightReel>(w).lastMoment = HighlightMoment{}; // a new match repeats nothing
    const MatchState& s = GetMatchState(w);
    std::array<ecs::Entity, MAX_CONTESTANTS> seats{};
    u32 n = 0;
    w.Query<MatchPlayer>().Each([&](ecs::Entity e, MatchPlayer&) { seats[n++] = e; });
    for (u32 i = 0; i < n; ++i) {
        const MatchPlayer& mp = *w.Get<MatchPlayer>(seats[i]);
        const bool isBot = mp.isHuman == 0;
        if (isBot && !w.Has<BotBrain>(seats[i])) {
            BotBrain brain = MakeBot(s.botType, mp.player, s.seed);
            brain.persona = GetSeatPersona(mp.player); // the match's computers have characters
            w.Add<BotBrain>(seats[i], brain);
        } else if (!isBot && w.Has<BotBrain>(seats[i])) {
            w.Remove<BotBrain>(seats[i]);
        }
    }
}

} // namespace nuts_bolts::game
