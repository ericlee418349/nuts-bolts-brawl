#pragma once

#include <SDL3/SDL.h>

#include "ecs/world.hpp"
#include "match/match.hpp"
#include "theme.hpp"
#include "view/match_view.hpp"

namespace nuts_bolts::game {

// The computers' lines (fx/banter) as paper speech bubbles: over the speaker's rig (or its
// ghost) while a contest is on screen, else stacked in the bottom-left corner. Reads the FX
// World, the match and the match view; draws only.
void drawBanter(SDL_Renderer* r, ecs::World& fx, MatchFlow& match, MatchView& view, const Theme& theme);

} // namespace nuts_bolts::game
