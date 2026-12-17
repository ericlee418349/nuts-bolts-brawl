#include "match/awards.hpp"

#include <algorithm>
#include <array>

#include "event/event_components.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

namespace {

// The least that wins each kind, in the order of AwardKind: below it a title would be for
// nothing much (half the bot matches had a "frequent flyer" for 1.8 s in the air).
constexpr std::array<f32, kAwardKinds> kAwardMinimum{
    5.0f, // MostBroken: parts lost
    2.5f, // FrequentFlyer: seconds in the air
    2.0f, // BestSupporting: knockouts without an event win
    2.0f, // Poltergeist: ghost drops
    3.0f, // Daredevil: falls
};

// How much player p earned award kind k, before the minimum.
f32 rawAwardValue(const AwardStats& a, AwardKind kind) {
    switch (kind) {
    case AwardKind::MostBroken:
        return a.breaks;
    case AwardKind::FrequentFlyer:
        return a.longestAir;
    case AwardKind::BestSupporting:
        return a.wins == 0 ? static_cast<f32>(a.kos) : 0.0f;
    case AwardKind::Poltergeist:
        return a.ghostDrops;
    case AwardKind::Daredevil:
        return a.falls;
    case AwardKind::Count:
        break;
    }
    return 0.0f;
}

// What player p earned award kind k with, or 0 when it is under that kind's minimum.
f32 awardValue(const AwardStats& a, AwardKind kind) {
    const f32 v = rawAwardValue(a, kind);
    return v >= kAwardMinimum[static_cast<u32>(kind) % kAwardKinds] ? v : 0.0f;
}

// Hands out titles kind by kind in the given order, one title per player at most: each goes to
// the best value, then the lower total.
AwardState awardInOrder(const std::array<AwardStats, kMaxContestants>& stats,
                        const std::array<u16, kMaxContestants>& scores, u32 n,
                        const std::array<u8, kAwardKinds>& order) {
    AwardState out;
    std::array<u8, kMaxContestants> titled{};
    for (const u8 k : order) {
        const AwardKind kind = static_cast<AwardKind>(k);
        u8 best = kNoPlayer;
        f32 bestValue = 0.0f;
        for (u32 p = 0; p < n; ++p) {
            const f32 v = awardValue(stats[p], kind);
            const bool better =
                best == kNoPlayer || v > bestValue || (v == bestValue && scores[p] < scores[best]);
            if (v > 0.0f && titled[p] == 0 && better) {
                best = static_cast<u8>(p);
                bestValue = v;
            }
        }
        if (best != kNoPlayer) {
            out.awards[out.count++] = Award{kind, best, bestValue};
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
AwardState computeAwards(const std::array<AwardStats, kMaxContestants>& stats,
                         const std::array<u16, kMaxContestants>& scores, u32 players) {
    const u32 n = std::min(players, kMaxContestants);
    std::array<u8, kAwardKinds> order{};
    for (u32 k = 0; k < kAwardKinds; ++k) {
        order[k] = static_cast<u8>(k);
    }
    AwardState best = awardInOrder(stats, scores, n, order);
    while (std::next_permutation(order.begin(), order.end())) {
        AwardState tryIt = awardInOrder(stats, scores, n, order);
        if (tryIt.count > best.count) {
            best = tryIt;
        }
    }
    std::sort(best.awards.begin(), best.awards.begin() + best.count,
              [](const Award& x, const Award& y) { return x.kind < y.kind; });
    return best;
}

} // namespace nuts_bolts::game
