#pragma once

#include <array>

#include "arena/event_arena.hpp"
#include "event/event_components.hpp"

namespace nuts_bolts::game {

// Final standings: total score, then points won in contests (awards count less than winning), then
// contests won, then the better place in the last contest. Seats still level after all that share the
// better place, so the seat number never decides the match.
Ranking computeFinalRanking(const std::array<u16, kMaxContestants>& scores,
                            const std::array<u16, kMaxContestants>& contestPoints, u32 playerCount,
                            const std::array<u8, kMaxContestants>& contestWins = {},
                            const std::array<u8, kMaxContestants>& lastPlace = {});

} // namespace nuts_bolts::game
