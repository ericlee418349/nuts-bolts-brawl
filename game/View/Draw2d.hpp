#pragma once

#include <SDL3/SDL.h>

#include <span>
#include <string>
#include <string_view>

#include "Core/Color.hpp"
#include "Core/Math.hpp"
#include "Core/Types.hpp"
#include "View/Font.hpp"

namespace nuts_bolts::game {

// Immediate-mode 2D helpers in screen pixels. Vertex data lives on the stack.

void FillConvex(SDL_Renderer* r, std::span<const Vec2> points, Color color);
void FillDisc(SDL_Renderer* r, Vec2 center, f32 radius, Color color);
void StrokeConvex(SDL_Renderer* r, std::span<const Vec2> points, Color color);
// The font text is drawn with; nullptr (tests, a missing font file) falls back to SDL's 8x8
// debug font, which has ASCII only.
void SetUiFont(Font* font);
// Text px pixels tall per line whose first line's top sits at anchor: align places it left
// of, around or right of anchor.x, and the block is turned by angle radians about anchor.
void DrawUiText(SDL_Renderer* r, Vec2 anchor, f32 px, Color color, std::string_view text,
                TextAlign align = TextAlign::Left, f32 angle = 0.0f);
// DrawUiText with an edge of edge colour all round, so it reads over anything (big numbers,
// impact words).
void DrawOutlinedText(SDL_Renderer* r, Vec2 anchor, f32 px, Color fill, Color edge, std::string_view text,
                      TextAlign align = TextAlign::Left, f32 angle = 0.0f);
f32 MeasureTextWidth(std::string_view text, f32 px);
// text with line breaks added so no line is wider than width at px (breaks between any two
// characters: Chinese has no spaces to break at).
std::string WrapText(std::string_view text, f32 px, f32 width);

Color ScaleColor(Color c, f32 k);
Color MixColor(Color a, Color b, f32 t);

} // namespace nuts_bolts::game
