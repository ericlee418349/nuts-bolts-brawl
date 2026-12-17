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
void enterLobby(ecs::World& w);
void tickLobby(ecs::World& w, const ecs::TickContext& ctx);
void exitLobby(ecs::World& w);

// The contest card; the person picks what to start building from.
void enterBrief(ecs::World& w);
void tickBrief(ecs::World& w, const ecs::TickContext& ctx);

// Every seat edits its design on the bench until the people say ready.
void enterBuild(ecs::World& w);
void tickBuild(ecs::World& w, const ecs::TickContext& ctx);
void exitBuild(ecs::World& w);

// Countdown, play and outro share one contest arena.
void enterCountdown(ecs::World& w);
void tickCountdown(ecs::World& w, const ecs::TickContext& ctx);
void enterPlay(ecs::World& w);
void tickPlay(ecs::World& w, const ecs::TickContext& ctx);
void enterOutro(ecs::World& w);
void tickOutro(ecs::World& w, const ecs::TickContext& ctx);

// The round's best moment again (the view replays it).
void enterHighlight(ecs::World& w);
void tickHighlight(ecs::World& w, const ecs::TickContext& ctx);

// Rank, score, and carry the damage over.
void enterResults(ecs::World& w);
void tickResults(ecs::World& w, const ecs::TickContext& ctx);
void exitResults(ecs::World& w);

// Four discounted parts; trailing players pick first.
void enterMarket(ecs::World& w);
void tickMarket(ecs::World& w, const ecs::TickContext& ctx);

// Titles revealed one by one; points are added when they have all been seen.
void enterAwards(ecs::World& w);
void tickAwards(ecs::World& w, const ecs::TickContext& ctx);
void exitAwards(ecs::World& w);

// The final standings.
void enterFinal(ecs::World& w);
void tickFinal(ecs::World& w, const ecs::TickContext& ctx);

} // namespace nuts_bolts::game
