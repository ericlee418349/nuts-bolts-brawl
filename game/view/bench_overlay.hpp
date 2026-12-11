#pragma once

#include <SDL3/SDL.h>

#include "bench/bench.hpp"
#include "theme.hpp"
#include "view/arena_view.hpp"

namespace prosthetic::game {

// Draws one player's build bench HUD over its arena pane: mode, cost, chosen part, the socket
// cursor, key bindings next to each part, the last edit message and a control hint.
void drawBenchOverlay(SDL_Renderer* r, ArenaView& view, BuildBench& bench, u32 player, const Theme& theme);

} // namespace prosthetic::game
