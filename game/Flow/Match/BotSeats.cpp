#include "Match/BotSeats.hpp"

#include <algorithm>
#include <array>

#include "Arena/Arena.hpp"
#include "Blueprint/Blueprint.hpp"
#include "Bot/BotBrain.hpp"
#include "Bot/BotDesign.hpp"
#include "Contest/ContestComponents.hpp"
#include "Core/Rng.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Match/MatchAccess.hpp"
#include "Match/MatchComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

u32 GetBotDeal(const MatchState& s, u8 player) {
    std::array<u8, MAX_CONTESTANTS> deal{0, 1, 2, 3};
    Pcg32 rng(s.seed, 0x626f7473ull); // "bots"
    for (u32 i = MAX_CONTESTANTS - 1; i > 0; --i) {
        std::swap(deal[i], deal[rng.NextBelow(i + 1)]);
    }
    return deal[player % MAX_CONTESTANTS];
}

BotDesign CreateSeatBotDesign(const MatchState& s, const MatchPlayer& mp, u32 round, f32 budget,
                              const Coupon& coupon, const Tuning& t) {
    const u32 deal = GetBotDeal(s, mp.player);
    return CreateBotDesign(deal, deal + round, s.order[std::min<u32>(round, MAX_ROUNDS - 1u)], budget, coupon,
                           t, mp.poolUse);
}

} // namespace nuts_bolts::game
