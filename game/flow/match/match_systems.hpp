#pragma once

#include "ecs/scheduler.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// The two systems of a match tick (MatchFlowPhase); MatchFlow adds them to its scheduler.

// Think: bots' frames for this tick (written into MatchFrames).
void writeBotFramesSystem(ecs::World& w, const ecs::TickContext& ctx);
// Flow: runs the current phase's tick and any phase change it asks for.
void updateMatchPhaseSystem(ecs::World& w, const ecs::TickContext& ctx);

// Runs the phase changes asked for; an enter may ask for another at once (the lobby goes
// straight on, a bots-only brief too).
void changePhases(ecs::World& w);

} // namespace nuts_bolts::game
