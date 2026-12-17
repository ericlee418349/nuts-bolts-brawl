#pragma once

#include <SDL3/SDL.h>

#include "core/math.hpp"
#include "ecs/world.hpp"
#include "input/input_components.hpp"

namespace nuts_bolts::game {

// Draws the TouchStick and TouchButton entities of the input World; held buttons are filled.
void DrawTouchOverlay(SDL_Renderer* r, ecs::World& inputWorld);

} // namespace nuts_bolts::game
