#include "match/standings.hpp"

#include <algorithm>
#include <array>

#include "arena/event_arena.hpp"
#include "event/event_components.hpp"

namespace nuts_bolts::game {

Ranking finalRanking(const std::array<u16, kMaxContestants>& scores,
                     const std::array<u16, kMaxContestants>& eventPoints, u32 players,
                     const std::array<u8, kMaxContestants>& eventWins,
                     const std::array<u8, kMaxContestants>& lastPlace) {
    Ranking r;
    r.count = std::min(players, kMaxContestants);
    r.order = {0, 1, 2, 3};
    const auto ahead = [&](u8 a, u8 b) {
        if (scores[a] != scores[b]) {
            return scores[a] > scores[b];
        }
        if (eventPoints[a] != eventPoints[b]) {
            return eventPoints[a] > eventPoints[b];
        }
        if (eventWins[a] != eventWins[b]) {
            return eventWins[a] > eventWins[b];
        }
        return lastPlace[a] < lastPlace[b]; // the better finish in the last event
    };
    std::stable_sort(r.order.begin(), r.order.begin() + r.count, ahead);
    for (u32 i = 0; i < r.count; ++i) {
        const bool level = i > 0 && !ahead(r.order[i - 1], r.order[i]);
        r.place[i] = level ? r.place[i - 1] : static_cast<u8>(i);
    }
    return r;
}

} // namespace nuts_bolts::game
