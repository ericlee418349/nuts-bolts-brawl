#pragma once

#include <SDL3/SDL.h>

#include "core/math.hpp"
#include "input/touch_controls.hpp"

namespace po::game {

// Small immediate-mode drawing helpers on top of SDL_Renderer. All vertex data lives in
// fixed-size stack arrays, so none of these allocate.

void drawCircle(SDL_Renderer* r, Vec2 center, f32 radius, SDL_FColor color);
void fillCircle(SDL_Renderer* r, Vec2 center, f32 radius, SDL_FColor color);

// Draws the virtual stick and buttons; pressed buttons are filled.
void drawTouchOverlay(SDL_Renderer* r, const input::TouchControls& touch);

} // namespace po::game
