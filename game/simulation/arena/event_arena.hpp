#pragma once

#include <array>
#include <memory>

#include "arena/arena.hpp"
#include "event/event_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

// An event as a whole: the Arena it plays in, from the first countdown tick to the ranking.

// Builds the event: arena, layout, hazards, contestants and their rigs at the spawn points.
std::unique_ptr<Arena> createEventArena(const Tuning& tuning, const EventSetup& setup);

// Starts the event clock (end of the countdown).
void startEvent(Arena& arena);
// The rules have a result (everyone finished, one standing). eventEnded is what ends play: this,
// or the time limit, as decided by the simulation (EventClock::ended).
bool eventOver(Arena& arena);
bool eventEnded(Arena& arena);

// Ties (neither contestant before the other: a 0:0 heist) share the better place, so the
// seat number never decides a result.
struct Ranking {
    std::array<u8, kMaxContestants> order{}; // players, best first (by seat among ties)
    std::array<u8, kMaxContestants> place{}; // place of order[i], 0 = first
    u32 count = 0;
};
Ranking rankEvent(Arena& arena);

// Start positions for an event: a permutation of the slots drawn from the event seed.
std::array<u8, kMaxContestants> startSlots(u64 seed);

} // namespace nuts_bolts::game
