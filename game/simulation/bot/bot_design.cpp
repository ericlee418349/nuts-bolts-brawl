#include "bot/bot_design.hpp"

#include <algorithm>
#include <array>
#include <string_view>
#include <vector>

#include "blueprint/archetypes.hpp"
#include "blueprint/starter_blueprint.hpp"
#include "parts/part_catalog.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 COST_SLACK = 1e-4f;

// How well each archetype does in each contest: its win rate in percent against the other
// archetypes (nb_sim archetypes suite, 200 seeds x 4 mutators, docs/balance/2026-12-13-bot-budget.md),
// in ContestType order: bridge, ring, heist, sumo, hill.
struct ArchetypeWinRates {
    std::string_view name;
    std::array<u8, CONTEST_COUNT> winRateByContest;
};
constexpr std::array<ArchetypeWinRates, 10> ARCHETYPE_WIN_RATES{{
    {"blender", {27, 21, 29, 19, 43}},
    {"bruiser", {16, 28, 34, 33, 25}},
    {"crawler", {15, 30, 16, 15, 8}},
    {"grabber", {21, 24, 28, 19, 17}},
    {"magneto", {20, 26, 14, 14, 28}}, // 2026-12-14, with the magnet, suction foot and tape roll
    {"one-key", {19, 22, 30, 22, 26}},
    {"pogo", {16, 19, 29, 15, 23}},
    {"prankster", {19, 28, 27, 49, 30}},
    {"rocket", {69, 36, 27, 39, 35}},
    {"speedster", {27, 21, 24, 22, 28}},
}};
constexpr u8 STARTER_WIN_RATE = 20; // the dealt starter, never measured against the archetypes

// Two archetypes per pool, chosen so every pool has a good pick for some contests and no pool
// is best everywhere (each pool's best win rate summed over the four contests is 101-111).
// Rocket is left out: it wins 69% of bridges, and the bot dealt it won 41-43% of matches
// even when it was not allowed to build it twice.
constexpr std::array<std::array<std::string_view, 2>, BOT_POOLS> POOLS{{
    {"crawler", "speedster"},
    {"bruiser", "grabber"},
    {"blender", "magneto"},
    {"prankster", "pogo"},
}};

u8 FindWinRate(std::string_view name, ContestType contest) {
    for (const ArchetypeWinRates& f : ARCHETYPE_WIN_RATES) {
        if (f.name == name) {
            return f.winRateByContest[static_cast<u32>(contest)];
        }
    }
    return STARTER_WIN_RATE;
}

const Blueprint* FindArchetype(std::string_view name) {
    static const std::vector<Archetype> ALL_ENTRIES = CreateBuiltinArchetypes();
    for (const Archetype& a : ALL_ENTRIES) {
        if (a.name == name) {
            return &a.blueprint;
        }
    }
    return nullptr;
}

bool IsLeaf(const Blueprint& bp, u32 node) {
    for (u32 i = node + 1; i < bp.count; ++i) {
        if (bp.nodes[i].parent == static_cast<i8>(node)) {
            return false;
        }
    }
    return true;
}

} // namespace

f32 ComputeCostWithCoupon(const Blueprint& bp, const Tuning& t, const Coupon& coupon) {
    return ComputeTotalCost(bp, t) - ComputeCouponDiscount(bp, t, coupon);
}

Blueprint TrimToBudget(Blueprint bp, f32 budget, const Tuning& t, const Coupon& coupon) {
    while (bp.count > 0 && ComputeCostWithCoupon(bp, t, coupon) > budget + COST_SLACK) {
        i32 drop = NO_NODE;
        for (u32 i = 0; i < bp.count; ++i) {
            if (!IsLeaf(bp, i)) {
                continue;
            }
            if (drop == NO_NODE) {
                drop = static_cast<i32>(i);
                continue;
            }
            const PartNode& a = bp.nodes[i];
            const PartNode& b = bp.nodes[static_cast<u32>(drop)];
            const bool isWheelA = a.type == PartType::Wheel;
            const bool isWheelB = b.type == PartType::Wheel;
            const f32 aCost = GetPartStats(t, a.type).cost;
            const f32 bCost = GetPartStats(t, b.type).cost;
            // Later leaves win ties: the parts added last are the least essential.
            if (isWheelA != isWheelB ? isWheelB : aCost >= bCost) {
                drop = static_cast<i32>(i);
            }
        }
        RemoveSubtree(bp, drop, nullptr, nullptr);
    }
    return bp;
}

BotDesign CreateBotDesign(u32 pool, u32 starterVariant, ContestType contest, f32 budget, const Coupon& coupon,
                          const Tuning& t, const PoolUse& used) {
    struct DesignOption {
        Blueprint design;
        i32 rate;
        u8 optionIndex;
    };
    std::array<DesignOption, POOL_OPTIONS> options{};
    u32 count = 0;
    const auto add = [&](const Blueprint& bp, u8 rate, u8 optionIndex) {
        options[count++] = DesignOption{
            bp, static_cast<i32>(rate) - static_cast<i32>(REPEAT_PENALTY) * used[optionIndex], optionIndex};
    };
    add(CreateStarterBlueprint(starterVariant), STARTER_WIN_RATE, 0);
    u8 optionIndex = 1;
    for (std::string_view name : POOLS[pool % BOT_POOLS]) {
        if (const Blueprint* bp = FindArchetype(name)) {
            add(*bp, FindWinRate(name, contest), optionIndex);
        }
        ++optionIndex;
    }
    const DesignOption* best = nullptr;
    const DesignOption* bestAny = &options[0];
    for (u32 i = 0; i < count; ++i) {
        const DesignOption& o = options[i];
        if (o.rate > bestAny->rate) {
            bestAny = &o;
        }
        if (ComputeCostWithCoupon(o.design, t, coupon) <= budget + COST_SLACK &&
            (best == nullptr || o.rate > best->rate)) {
            best = &o;
        }
    }
    const auto rateOf = [](const DesignOption& o) { return static_cast<u8>(std::max(0, o.rate)); };
    if (best != nullptr) {
        return BotDesign{best->design, rateOf(*best), best->optionIndex, false};
    }
    return BotDesign{TrimToBudget(bestAny->design, budget, t, coupon), rateOf(*bestAny), bestAny->optionIndex,
                     true};
}

} // namespace nuts_bolts::game
