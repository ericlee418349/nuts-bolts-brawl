#pragma once

#include "blueprint/blueprint.hpp"
#include "bot/bot.hpp"
#include "event/event_components.hpp"

namespace nuts_bolts::game {

// What a bot seat builds before a contest. Each bot draws from a small pool of designs (its
// dealt starter plus two archetypes, kBotPools) and builds the one that does best in the coming
// contest among those the budget allows, counting the market coupon. When none fits, it builds the
// best one cut down to the budget. Pools are dealt to seats per match, like the starters, so no
// seat always gets the strong one.
inline constexpr u32 kBotPools = 4;
inline constexpr u32 kPoolOptions = 3; // the starter, then the pool's two archetypes
// A design the bot already built this match counts this many points of win rate less for each
// time it did, so one strong archetype does not carry a pool through every contest.
inline constexpr u8 kRepeatPenalty = 10;
using PoolUse = std::array<u8, kPoolOptions>; // times each option was built this match
struct BotDesign {
    Blueprint design;
    u8 winRate = 0;     // how the chosen design does in the contest (percent, after repeats, before any trim)
    u8 optionIndex = 0; // which pool option it is (PoolUse index)
    bool isTrimmed = false; // nothing in the pool fitted: the best one was cut down
};
BotDesign createBotDesign(u32 pool, u32 starterVariant, ContestType contest, f32 budget, const Coupon& coupon,
                          const Tuning& t, const PoolUse& used = {});

// What the design costs once the coupon is taken off.
f32 computeCostWithCoupon(const Blueprint& bp, const Tuning& t, const Coupon& coupon);

// Drops leaf parts, dearest first (wheels last, so it still rolls), until the design costs no
// more than budget.
Blueprint trimToBudget(Blueprint bp, f32 budget, const Tuning& t, const Coupon& coupon);

} // namespace nuts_bolts::game
