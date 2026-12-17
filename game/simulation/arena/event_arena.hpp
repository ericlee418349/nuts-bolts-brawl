#pragma once

#include <array>
#include <memory>

#include "arena/arena.hpp"
#include "event/event_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

// A contest as a whole: the Arena it plays in, from the first countdown tick to the ranking.

// Builds the contest: arena, layout, hazards, contestants and their rigs at the spawn points.
std::unique_ptr<Arena> createContestArena(const Tuning& tuning, const ContestSetup& setup);

// Starts the contest clock (end of the countdown).
void startContest(Arena& arena);
// The rules have a result (everyone finished, one standing). hasContestEnded is what ends play: this,
// or the time limit, as decided by the simulation (ContestClock::ended).
bool isContestOver(Arena& arena);
bool hasContestEnded(Arena& arena);

// Ties (neither contestant before the other: a 0:0 heist) share the better place, so the
// seat number never decides a result.
struct Ranking {
    std::array<u8, kMaxContestants> order{}; // players, best first (by seat among ties)
    std::array<u8, kMaxContestants> place{}; // place of order[i], 0 = first
    u32 count = 0;
};
Ranking rankContest(Arena& arena);

// Start positions for a contest: a permutation of the slots drawn from the contest seed.
std::array<u8, kMaxContestants> createStartSlots(u64 seed);

} // namespace nuts_bolts::game
