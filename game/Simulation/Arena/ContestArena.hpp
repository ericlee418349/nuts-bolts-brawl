#pragma once

#include <array>
#include <memory>

#include "Arena/Arena.hpp"
#include "Contest/ContestComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

// A contest as a whole: the Arena it plays in, from the first countdown tick to the ranking.

// Builds the contest: arena, layout, hazards, contestants and their rigs at the spawn points.
std::unique_ptr<Arena> CreateContestArena(const Tuning& tuning, const ContestSetup& setup);

// Starts the contest clock (end of the countdown).
void StartContest(Arena& arena);
// The rules have a result (everyone finished, one standing). HasContestEnded is what ends play: this,
// or the time limit, as decided by the simulation (ContestClock::ended).
bool IsContestOver(Arena& arena);
bool HasContestEnded(Arena& arena);

// Ties (neither contestant before the other: a 0:0 heist) share the better place, so the
// seat number never decides a result.
struct Ranking {
    std::array<u8, MAX_CONTESTANTS> order{}; // players, best first (by seat among ties)
    std::array<u8, MAX_CONTESTANTS> place{}; // place of order[i], 0 = first
    u32 count = 0;
};
Ranking RankContest(Arena& arena);

// Start positions for a contest: a permutation of the slots drawn from the contest seed.
std::array<u8, MAX_CONTESTANTS> CreateStartSlots(u64 seed);

} // namespace nuts_bolts::game
