#pragma once

#include "Ecs/Scheduler.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// The phases of a match, one file each; UpdateMatchPhaseSystem.cpp has the table that calls them. enter sets
// the phase up, tick runs every tick and asks for the next phase in MatchState::next, exit (not
// every phase has one) puts things away.

// Resets the match; people take the first seats and bots the others.
void EnterLobby(ecs::World& w);
void TickLobby(ecs::World& w, const ecs::TickContext& ctx);
void ExitLobby(ecs::World& w);

// The contest card; the person picks what to start building from.
void EnterBrief(ecs::World& w);
void TickBrief(ecs::World& w, const ecs::TickContext& ctx);

// Every seat edits its design on the bench until the people say ready.
void EnterBuild(ecs::World& w);
void TickBuild(ecs::World& w, const ecs::TickContext& ctx);
void ExitBuild(ecs::World& w);

// Countdown, play and outro share one contest arena.
void EnterCountdown(ecs::World& w);
void TickCountdown(ecs::World& w, const ecs::TickContext& ctx);
void EnterPlay(ecs::World& w);
void TickPlay(ecs::World& w, const ecs::TickContext& ctx);
void EnterOutro(ecs::World& w);
void TickOutro(ecs::World& w, const ecs::TickContext& ctx);

// The round's best moment again (the view replays it).
void EnterHighlight(ecs::World& w);
void TickHighlight(ecs::World& w, const ecs::TickContext& ctx);

// Rank, score, and carry the damage over.
void EnterResults(ecs::World& w);
void TickResults(ecs::World& w, const ecs::TickContext& ctx);
void ExitResults(ecs::World& w);

// Four discounted parts; trailing players pick first.
void EnterMarket(ecs::World& w);
void TickMarket(ecs::World& w, const ecs::TickContext& ctx);

// Titles revealed one by one; points are added when they have all been seen.
void EnterAwards(ecs::World& w);
void TickAwards(ecs::World& w, const ecs::TickContext& ctx);
void ExitAwards(ecs::World& w);

// The final standings.
void EnterFinal(ecs::World& w);
void TickFinal(ecs::World& w, const ecs::TickContext& ctx);

} // namespace nuts_bolts::game
