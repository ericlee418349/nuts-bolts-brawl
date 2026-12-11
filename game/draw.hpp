#pragma once

#include <SDL3/SDL.h>

#include "core/math.hpp"
#include "ecs/world.hpp"
#include "input/input_components.hpp"

namespace po::game {

// Small immediate-mode drawing helpers on top of SDL_Renderer. All vertex data lives in
// fixed-size stack arrays, so none of these allocate.

void drawCircle(SDL_Renderer* r, Vec2 center, f32 radius, SDL_FColor color);
void fillCircle(SDL_Renderer* r, Vec2 center, f32 radius, SDL_FColor color);

// Draws the TouchStick and TouchButton entities of the input World; held buttons are filled.
void drawTouchOverlay(SDL_Renderer* r, ecs::World& inputWorld);

} // namespace po::game
