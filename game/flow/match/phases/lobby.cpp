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

void lobbyEnter(ecs::World& w) {
    MatchState& s = matchState(w);
    const Tuning& t = matchTuning(w);
    s.round = 0;
    s.hash = 0;
    s.results = {};
    // A fresh event order every match.
    Pcg32 rng(s.seed, 0x6f72646572ull);
    std::array<EventId, kEventCount> pool{EventId::Bridge, EventId::Ring, EventId::Heist, EventId::Sumo,
                                          EventId::Hill};
    for (u32 i = kEventCount - 1; i > 0; --i) {
        std::swap(pool[i], pool[rng.nextBelow(i + 1)]);
    }
    std::copy(pool.begin(), pool.begin() + s.rounds, s.order.begin());
    forSeats(w, [&](MatchPlayer& mp) {
        mp.design = Blueprint{};
        mp.budget = t.budget.initial;
        mp.poolUse = {};
        mp.score = 0;
        mp.ready = 0;
        mp.coupon = PartType::Count;
        mp.breaks = 0;
        mp.falls = 0;
        mp.kos = 0;
        mp.ghostDrops = 0;
        mp.longestAir = 0.0f;
        mp.human = s.botsOnly == 0 && mp.player < s.people ? 1 : 0;
    });
    s.screen = kHumanSeat;
    s.next = MatchPhase::Brief; // nothing to wait for: the lobby only resets
}

void lobbyTick(ecs::World&, const ecs::TickContext&) {}

void lobbyExit(ecs::World& w) {
    ecs::singleton<HighlightReel>(w).last = HighlightMoment{}; // a new match repeats nothing
    const MatchState& s = matchState(w);
    std::array<ecs::Entity, kMaxContestants> seats{};
    u32 n = 0;
    w.query<MatchPlayer>().each([&](ecs::Entity e, MatchPlayer&) { seats[n++] = e; });
    for (u32 i = 0; i < n; ++i) {
        const MatchPlayer& mp = *w.get<MatchPlayer>(seats[i]);
        const bool bot = mp.human == 0;
        if (bot && !w.has<BotBrain>(seats[i])) {
            BotBrain brain = makeBot(s.botKind, mp.player, s.seed);
            brain.persona = seatPersona(mp.player); // the match's computers have characters
            w.add<BotBrain>(seats[i], brain);
        } else if (!bot && w.has<BotBrain>(seats[i])) {
            w.remove<BotBrain>(seats[i]);
        }
    }
}

} // namespace nuts_bolts::game
