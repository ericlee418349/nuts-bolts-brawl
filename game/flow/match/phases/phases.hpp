#pragma once

#include "ecs/scheduler.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// The phases of a match, one file each; match_flow.cpp has the table that calls them. enter sets
// the phase up, tick runs every tick and asks for the next phase in MatchState::next, exit (not
// every phase has one) puts things away.

// Resets the match; people take the first seats and bots the others.
void lobbyEnter(ecs::World& w);
void lobbyTick(ecs::World& w, const ecs::TickContext& ctx);
void lobbyExit(ecs::World& w);

// The event card; the person picks what to start building from.
void briefEnter(ecs::World& w);
void briefTick(ecs::World& w, const ecs::TickContext& ctx);

// Every seat edits its design on the bench until the people say ready.
void buildEnter(ecs::World& w);
void buildTick(ecs::World& w, const ecs::TickContext& ctx);
void buildExit(ecs::World& w);

// Countdown, play and outro share one event arena.
void countdownEnter(ecs::World& w);
void countdownTick(ecs::World& w, const ecs::TickContext& ctx);
void playEnter(ecs::World& w);
void playTick(ecs::World& w, const ecs::TickContext& ctx);
void outroEnter(ecs::World& w);
void outroTick(ecs::World& w, const ecs::TickContext& ctx);

// The round's best moment again (the view replays it).
void highlightEnter(ecs::World& w);
void highlightTick(ecs::World& w, const ecs::TickContext& ctx);

// Rank, score, and carry the damage over.
void resultsEnter(ecs::World& w);
void resultsTick(ecs::World& w, const ecs::TickContext& ctx);
void resultsExit(ecs::World& w);

// Four discounted parts; trailing players pick first.
void marketEnter(ecs::World& w);
void marketTick(ecs::World& w, const ecs::TickContext& ctx);

// Titles revealed one by one; points are added when they have all been seen.
void awardsEnter(ecs::World& w);
void awardsTick(ecs::World& w, const ecs::TickContext& ctx);
void awardsExit(ecs::World& w);

// The final standings.
void finalEnter(ecs::World& w);
void finalTick(ecs::World& w, const ecs::TickContext& ctx);

} // namespace nuts_bolts::game
