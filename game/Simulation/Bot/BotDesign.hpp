#pragma once

#include "Blueprint/Blueprint.hpp"
#include "Bot/BotBrain.hpp"
#include "Contest/ContestComponents.hpp"

namespace nuts_bolts::game {

// What a bot seat builds before a contest. Each bot draws from a small pool of designs (its
// dealt starter plus two archetypes, BOT_POOLS) and builds the one that does best in the coming
// contest among those the budget allows, counting the market coupon. When none fits, it builds the
// best one cut down to the budget. Pools are dealt to seats per match, like the starters, so no
// seat always gets the strong one.
inline constexpr u32 BOT_POOLS = 4;
inline constexpr u32 POOL_OPTIONS = 3; // the starter, then the pool's two archetypes
// A design the bot already built this match counts this many points of win rate less for each
// time it did, so one strong archetype does not carry a pool through every contest.
inline constexpr u8 REPEAT_PENALTY = 10;
using PoolUse = std::array<u8, POOL_OPTIONS>; // times each option was built this match
struct BotDesign {
    Blueprint design;
    u8 winRate = 0;     // how the chosen design does in the contest (percent, after repeats, before any trim)
    u8 optionIndex = 0; // which pool option it is (PoolUse index)
    bool isTrimmed = false; // nothing in the pool fitted: the best one was cut down
};
BotDesign CreateBotDesign(u32 pool, u32 starterVariant, ContestType contest, f32 budget, const Coupon& coupon,
                          const Tuning& t, const PoolUse& used = {});

// What the design costs once the coupon is taken off.
f32 ComputeCostWithCoupon(const Blueprint& bp, const Tuning& t, const Coupon& coupon);

// Drops leaf parts, dearest first (wheels last, so it still rolls), until the design costs no
// more than budget.
Blueprint TrimToBudget(Blueprint bp, f32 budget, const Tuning& t, const Coupon& coupon);

} // namespace nuts_bolts::game
