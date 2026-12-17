#include "match/market.hpp"

#include <algorithm>
#include <array>

#include "event/event_components.hpp"

namespace nuts_bolts::game {

std::array<u8, kMaxContestants> computeMarketOrder(const std::array<u16, kMaxContestants>& scores,
                                                   u32 playerCount, u32 firstSeat) {
    std::array<u8, kMaxContestants> order{0, 1, 2, 3};
    const u32 n = std::min(playerCount, kMaxContestants);
    if (n == 0) {
        return order;
    }
    const auto turnIndex = [&](u8 p) { return (p + n - firstSeat % n) % n; };
    std::sort(order.begin(), order.begin() + n, [&](u8 a, u8 b) {
        return scores[a] != scores[b] ? scores[a] < scores[b] : turnIndex(a) < turnIndex(b);
    });
    return order;
}

} // namespace nuts_bolts::game
