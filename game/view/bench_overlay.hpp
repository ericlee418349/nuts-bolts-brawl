#pragma once

#include <SDL3/SDL.h>

#include "bench/bench.hpp"
#include "theme.hpp"
#include "view/arena_view.hpp"
#include "view/click_zones.hpp"

namespace prosthetic::game {

// Draws a player's build bench HUD over its arena pane and adds its controls to zones: mode,
// cost, the last edit message, every socket (click to select, right click to remove), the part
// palette, the selected part's keys and remove button, the test-drive switch and a hint.
void drawBenchOverlay(SDL_Renderer* r, ArenaView& view, BuildBench& bench, u32 player, const Theme& theme,
                      ClickZones& zones);

} // namespace prosthetic::game
