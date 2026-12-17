#pragma once

#include <SDL3/SDL.h>

#include "Ecs/World.hpp"
#include "Match/MatchFlow.hpp"
#include "Theme.hpp"
#include "View/MatchView.hpp"

namespace nuts_bolts::game {

// The computers' lines (Fx/Banter) as paper speech bubbles: over the speaker's rig (or its
// ghost) while a contest is on screen, else stacked in the bottom-left corner. Reads the FX
// World, the match and the match view; draws only.
void DrawBanter(SDL_Renderer* r, ecs::World& fx, MatchFlow& match, MatchView& view, const Theme& theme);

} // namespace nuts_bolts::game
