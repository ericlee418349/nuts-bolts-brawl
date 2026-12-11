#pragma once

#include <SDL3/SDL.h>

#include <span>

#include "core/color.hpp"
#include "core/math.hpp"
#include "core/types.hpp"

namespace prosthetic::game {

// Immediate-mode 2D helpers in screen pixels. Vertex data lives on the stack.

void fillConvex(SDL_Renderer* r, std::span<const Vec2> points, Color color);
void fillDisc(SDL_Renderer* r, Vec2 center, f32 radius, Color color);
void strokeConvex(SDL_Renderer* r, std::span<const Vec2> points, Color color);
// Text in SDL's 8x8 debug font, scaled by an integer-ish factor. ASCII only.
void drawText(SDL_Renderer* r, Vec2 topLeft, f32 scale, Color color, const char* text);
f32 textWidth(const char* text, f32 scale);

Color scaleColor(Color c, f32 k);
Color mixColor(Color a, Color b, f32 t);

} // namespace prosthetic::game
