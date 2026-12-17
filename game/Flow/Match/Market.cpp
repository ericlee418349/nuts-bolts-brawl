#include "Match/Market.hpp"

#include <algorithm>
#include <array>

#include "Contest/ContestComponents.hpp"

namespace nuts_bolts::game {

std::array<u8, MAX_CONTESTANTS> ComputeMarketOrder(const std::array<u16, MAX_CONTESTANTS>& scores,
                                                   u32 playerCount, u32 firstSeat) {
    std::array<u8, MAX_CONTESTANTS> order{0, 1, 2, 3};
    const u32 n = std::min(playerCount, MAX_CONTESTANTS);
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
