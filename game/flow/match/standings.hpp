#pragma once

#include <array>

#include "arena/event_arena.hpp"
#include "event/event_components.hpp"

namespace nuts_bolts::game {

// Final standings: total score, then points won in events (awards count less than winning), then
// events won, then the better place in the last event. Seats still level after all that share the
// better place, so the seat number never decides the match.
Ranking finalRanking(const std::array<u16, kMaxContestants>& scores,
                     const std::array<u16, kMaxContestants>& eventPoints, u32 players,
                     const std::array<u8, kMaxContestants>& eventWins = {},
                     const std::array<u8, kMaxContestants>& lastPlace = {});

} // namespace nuts_bolts::game
