#include "bot/bot_design.hpp"

#include <array>
#include <string_view>
#include <vector>

#include "parts/part_catalog.hpp"
#include "sandbox/sandbox_level.hpp"
#include "sim/archetypes.hpp"

namespace prosthetic::game {

namespace {

constexpr f32 kCostSlack = 1e-4f;

// How well each archetype does in each event: its win rate in percent against the other
// archetypes (po_sim archetypes suite, 200 seeds x 4 mutators, docs/balance/2026-12-13-bot-budget.md),
// in EventId order: bridge, ring, heist, sumo.
struct Fit {
    std::string_view name;
    std::array<u8, kEventCount> winRate;
};
constexpr std::array<Fit, 8> kFits{{
    {"blender", {27, 21, 29, 19}},
    {"bruiser", {16, 28, 34, 33}},
    {"crawler", {15, 30, 16, 15}},
    {"grabber", {21, 24, 28, 19}},
    {"pogo", {16, 19, 29, 15}},
    {"prankster", {19, 28, 27, 49}},
    {"rocket", {69, 36, 27, 39}},
    {"speedster", {27, 21, 24, 22}},
}};
constexpr u8 kStarterWinRate = 20; // the dealt starter, never measured against the archetypes

// Two archetypes per pool, so the strong designs (rocket, prankster, bruiser) end up on
// different bots and the field is mixed.
constexpr std::array<std::array<std::string_view, 2>, kBotPools> kPools{{
    {"rocket", "crawler"},
    {"bruiser", "blender"},
    {"speedster", "pogo"},
    {"prankster", "grabber"},
}};

u8 winRate(std::string_view name, EventId event) {
    for (const Fit& f : kFits) {
        if (f.name == name) {
            return f.winRate[static_cast<u32>(event)];
        }
    }
    return kStarterWinRate;
}

const Blueprint* archetype(std::string_view name) {
    static const std::vector<Archetype> kAll = builtinArchetypes();
    for (const Archetype& a : kAll) {
        if (a.name == name) {
            return &a.blueprint;
        }
    }
    return nullptr;
}

bool isLeaf(const Blueprint& bp, u32 node) {
    for (u32 i = node + 1; i < bp.count; ++i) {
        if (bp.nodes[i].parent == static_cast<i8>(node)) {
            return false;
        }
    }
    return true;
}

} // namespace

f32 costWithCoupon(const Blueprint& bp, const Tuning& t, const Coupon& coupon) {
    return totalCost(bp, t) - couponDiscount(bp, t, coupon);
}

Blueprint trimToBudget(Blueprint bp, f32 budget, const Tuning& t, const Coupon& coupon) {
    while (bp.count > 0 && costWithCoupon(bp, t, coupon) > budget + kCostSlack) {
        i32 drop = kNoNode;
        for (u32 i = 0; i < bp.count; ++i) {
            if (!isLeaf(bp, i)) {
                continue;
            }
            if (drop == kNoNode) {
                drop = static_cast<i32>(i);
                continue;
            }
            const PartNode& a = bp.nodes[i];
            const PartNode& b = bp.nodes[static_cast<u32>(drop)];
            const bool aWheel = a.type == PartType::Wheel;
            const bool bWheel = b.type == PartType::Wheel;
            const f32 aCost = partStats(t, a.type).cost;
            const f32 bCost = partStats(t, b.type).cost;
            // Later leaves win ties: the parts added last are the least essential.
            if (aWheel != bWheel ? bWheel : aCost >= bCost) {
                drop = static_cast<i32>(i);
            }
        }
        removeSubtree(bp, drop, nullptr, nullptr);
    }
    return bp;
}

BotDesign botDesign(u32 pool, u32 starterVariant, EventId event, f32 budget, const Coupon& coupon,
                    const Tuning& t) {
    struct Option {
        Blueprint design;
        u8 rate;
    };
    std::array<Option, 3> options{};
    u32 count = 0;
    options[count++] = Option{starterBlueprint(starterVariant), kStarterWinRate};
    for (std::string_view name : kPools[pool % kBotPools]) {
        if (const Blueprint* bp = archetype(name)) {
            options[count++] = Option{*bp, winRate(name, event)};
        }
    }
    const Option* best = nullptr;
    const Option* bestAny = &options[0];
    for (u32 i = 0; i < count; ++i) {
        const Option& o = options[i];
        if (o.rate > bestAny->rate) {
            bestAny = &o;
        }
        if (costWithCoupon(o.design, t, coupon) <= budget + kCostSlack &&
            (best == nullptr || o.rate > best->rate)) {
            best = &o;
        }
    }
    if (best != nullptr) {
        return BotDesign{best->design, best->rate, false};
    }
    return BotDesign{trimToBudget(bestAny->design, budget, t, coupon), bestAny->rate, true};
}

} // namespace prosthetic::game
