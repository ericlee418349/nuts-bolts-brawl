#include "Match/Awards.hpp"

#include <algorithm>
#include <array>

#include "Contest/ContestComponents.hpp"
#include "Rig/RigComponents.hpp"

namespace nuts_bolts::game {

namespace {

// The least that wins each kind, in the order of AwardType: below it a title would be for
// nothing much (half the bot matches had a "frequent flyer" for 1.8 s in the air).
constexpr std::array<f32, AWARD_TYPE_COUNT> AWARD_MINIMUM{
    5.0f, // MostBroken: parts lost
    2.5f, // FrequentFlyer: seconds in the air
    2.0f, // BestSupporting: knockouts without a contest win
    2.0f, // Poltergeist: ghost drops
    3.0f, // Daredevil: falls
};

// How much player p earned award kind k, before the minimum.
f32 GetRawAwardValue(const AwardStats& a, AwardType type) {
    switch (type) {
    case AwardType::MostBroken:
        return a.breaks;
    case AwardType::FrequentFlyer:
        return a.longestAir;
    case AwardType::BestSupporting:
        return a.wins == 0 ? static_cast<f32>(a.knockouts) : 0.0f;
    case AwardType::Poltergeist:
        return a.ghostDrops;
    case AwardType::Daredevil:
        return a.falls;
    case AwardType::Count:
        break;
    }
    return 0.0f;
}

// What player p earned award kind k with, or 0 when it is under that kind's minimum.
f32 GetAwardValue(const AwardStats& a, AwardType type) {
    const f32 v = GetRawAwardValue(a, type);
    return v >= AWARD_MINIMUM[static_cast<u32>(type) % AWARD_TYPE_COUNT] ? v : 0.0f;
}

// Hands out titles kind by kind in the given order, one title per player at most: each goes to
// the best value, then the lower total.
AwardState AssignAwardsInOrder(const std::array<AwardStats, MAX_CONTESTANTS>& stats,
                               const std::array<u16, MAX_CONTESTANTS>& scores, u32 n,
                               const std::array<u8, AWARD_TYPE_COUNT>& order) {
    AwardState out;
    std::array<u8, MAX_CONTESTANTS> titled{};
    for (const u8 k : order) {
        const AwardType type = static_cast<AwardType>(k);
        u8 best = NO_PLAYER;
        f32 bestValue = 0.0f;
        for (u32 p = 0; p < n; ++p) {
            const f32 v = GetAwardValue(stats[p], type);
            const bool isBetter =
                best == NO_PLAYER || v > bestValue || (v == bestValue && scores[p] < scores[best]);
            if (v > 0.0f && titled[p] == 0 && isBetter) {
                best = static_cast<u8>(p);
                bestValue = v;
            }
        }
        if (best != NO_PLAYER) {
            out.awards[out.count++] = Award{type, best, bestValue};
            titled[best] = 1;
        }
    }
    return out;
}

} // namespace

// One title each at most: awards are a laugh worth a point, never a way from last to second.
// Kind by kind in the listed order, unless another order hands out more titles (a player who
// tops an early list may be the only one eligible for a later one); there are 5! orders, so
// all are tried, and the first with the most titles wins. Shown in the listed order.
AwardState ComputeAwards(const std::array<AwardStats, MAX_CONTESTANTS>& stats,
                         const std::array<u16, MAX_CONTESTANTS>& scores, u32 playerCount) {
    const u32 n = std::min(playerCount, MAX_CONTESTANTS);
    std::array<u8, AWARD_TYPE_COUNT> order{};
    for (u32 k = 0; k < AWARD_TYPE_COUNT; ++k) {
        order[k] = static_cast<u8>(k);
    }
    AwardState best = AssignAwardsInOrder(stats, scores, n, order);
    while (std::next_permutation(order.begin(), order.end())) {
        AwardState tryIt = AssignAwardsInOrder(stats, scores, n, order);
        if (tryIt.count > best.count) {
            best = tryIt;
        }
    }
    std::sort(best.awards.begin(), best.awards.begin() + best.count,
              [](const Award& x, const Award& y) { return x.type < y.type; });
    return best;
}

} // namespace nuts_bolts::game
