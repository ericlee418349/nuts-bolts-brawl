#pragma once

#include "Contest/ContestComponents.hpp"
#include "Core/Math.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/World.hpp"

namespace nuts_bolts::game {

// Where ghosts may fly in each contest (world units).
struct GhostArea {
    Vec2 lower;
    Vec2 upper;
};
GhostArea GetGhostArea(ContestType contest);

// Rules phase, after eventLife: gives every rig-less player a ghost (and takes it away when
// the rig is back), moves ghosts with their player's stick, drops hazards on action 1 and
// clears hazards whose time is up. Only while the contest runs.
void UpdateGhostSystem(ecs::World& w, const ecs::TickContext& ctx);

const Ghost* FindGhost(ecs::World& w, u8 player);

} // namespace nuts_bolts::game
