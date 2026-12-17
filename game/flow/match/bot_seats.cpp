#include "match/bot_seats.hpp"

#include <algorithm>
#include <array>

#include "arena/arena.hpp"
#include "blueprint/blueprint.hpp"
#include "bot/bot.hpp"
#include "bot/bot_design.hpp"
#include "core/rng.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "match/match_access.hpp"
#include "match/match_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

u32 getBotDeal(const MatchState& s, u8 player) {
    std::array<u8, kMaxContestants> deal{0, 1, 2, 3};
    Pcg32 rng(s.seed, 0x626f7473ull); // "bots"
    for (u32 i = kMaxContestants - 1; i > 0; --i) {
        std::swap(deal[i], deal[rng.nextBelow(i + 1)]);
    }
    return deal[player % kMaxContestants];
}

BotDesign createSeatBotDesign(const MatchState& s, const MatchPlayer& mp, u32 round, f32 budget,
                              const Coupon& coupon, const Tuning& t) {
    const u32 deal = getBotDeal(s, mp.player);
    return createBotDesign(deal, deal + round, s.order[std::min<u32>(round, kMaxRounds - 1u)], budget, coupon,
                           t, mp.poolUse);
}

} // namespace nuts_bolts::game
