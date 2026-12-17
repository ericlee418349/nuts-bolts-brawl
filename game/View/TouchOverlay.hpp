#pragma once

#include <SDL3/SDL.h>

#include "Core/Math.hpp"
#include "Ecs/World.hpp"
#include "Input/InputComponents.hpp"

namespace nuts_bolts::game {

// Draws the TouchStick and TouchButton entities of the input World; held buttons are filled.
void DrawTouchOverlay(SDL_Renderer* r, ecs::World& inputWorld);

} // namespace nuts_bolts::game
