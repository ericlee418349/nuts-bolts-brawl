#include "Match/Standings.hpp"

#include <algorithm>
#include <array>

#include "Arena/ContestArena.hpp"
#include "Contest/ContestComponents.hpp"

namespace nuts_bolts::game {

Ranking ComputeFinalRanking(const std::array<u16, MAX_CONTESTANTS>& scores,
                            const std::array<u16, MAX_CONTESTANTS>& contestPoints, u32 playerCount,
                            const std::array<u8, MAX_CONTESTANTS>& contestWins,
                            const std::array<u8, MAX_CONTESTANTS>& lastPlace) {
    Ranking r;
    r.count = std::min(playerCount, MAX_CONTESTANTS);
    r.order = {0, 1, 2, 3};
    const auto ahead = [&](u8 a, u8 b) {
        if (scores[a] != scores[b]) {
            return scores[a] > scores[b];
        }
        if (contestPoints[a] != contestPoints[b]) {
            return contestPoints[a] > contestPoints[b];
        }
        if (contestWins[a] != contestWins[b]) {
            return contestWins[a] > contestWins[b];
        }
        return lastPlace[a] < lastPlace[b]; // the better finish in the last contest
    };
    std::stable_sort(r.order.begin(), r.order.begin() + r.count, ahead);
    for (u32 i = 0; i < r.count; ++i) {
        const bool isLevel = i > 0 && !ahead(r.order[i - 1], r.order[i]);
        r.place[i] = isLevel ? r.place[i - 1] : static_cast<u8>(i);
    }
    return r;
}

} // namespace nuts_bolts::game
