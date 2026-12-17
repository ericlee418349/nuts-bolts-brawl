#pragma once

#include <SDL3/SDL.h>

#include <array>

#include "core/color.hpp"
#include "core/math.hpp"
#include "core/types.hpp"
#include "parts/part_catalog.hpp"
#include "theme.hpp"

namespace nuts_bolts::game {

// The workshop look in screen pixels: kraft paper, a cutting mat, cards with drop shadows,
// masking tape, notebook paper, pins and star stickers. Angles are radians, clockwise on screen.

using Quad = std::array<Vec2, 4>;

// A small tilt in radians, at most maxDegrees either way, the same for the same seed every frame.
f32 GetTilt(u32 seed, f32 maxDegrees);
Color WithAlpha(Color c, f32 alpha);
// local (relative to an unturned rectangle's centre) turned by angle about center.
Vec2 GetCardPoint(Vec2 center, f32 angle, Vec2 local);
Quad MakeTurnedRect(Vec2 center, Vec2 size, f32 angle);

void FillQuad(SDL_Renderer* r, const Quad& corners, Color color);
// A straight stroke width pixels thick.
void DrawLine(SDL_Renderer* r, Vec2 a, Vec2 b, f32 width, Color color);
// A circle outline width pixels thick; dashed leaves every other segment out.
void DrawRing(SDL_Renderer* r, Vec2 center, f32 radius, f32 width, Color color, bool isDashed);

// Kraft paper with its printed dot grid; offset scrolls the dots (pixels).
void DrawKraft(SDL_Renderer* r, SDL_FRect area, const Theme& theme, Vec2 offset = Vec2{});
// The green cutting mat with its grid.
void DrawMat(SDL_Renderer* r, SDL_FRect area, const Theme& theme);
// A flat card (paper, a sticky note, cardboard) lying lift pixels above its drop shadow.
void DrawCard(SDL_Renderer* r, Vec2 center, Vec2 size, f32 angle, Color fill, const Theme& theme,
              f32 lift = 3.0f);
// A strip of masking tape.
void DrawTape(SDL_Renderer* r, Vec2 center, Vec2 size, f32 angle, const Theme& theme);
// A notebook page: a card with blue rules every ruling pixels below header and a red margin.
void DrawNotebook(SDL_Renderer* r, Vec2 center, Vec2 size, f32 angle, f32 header, f32 ruling,
                  const Theme& theme);
// A red push pin seen from above.
void DrawPin(SDL_Renderer* r, Vec2 position, const Theme& theme);
// A five-pointed star sticker with a white edge.
void DrawStar(SDL_Renderer* r, Vec2 center, f32 radius, f32 angle, Color fill, const Theme& theme);
// A crown emblem inside a round sticker. It stays upright as the game piece rolls.
void DrawCrownMark(SDL_Renderer* r, Vec2 center, f32 radius, f32 angle, const Theme& theme);
// Highlight and tied neck on a balloon sticker, with the neck toward its rig socket.
void DrawBalloonMark(SDL_Renderer* r, Vec2 center, f32 radius, f32 angle, const Theme& theme);
// A compact type cue drawn over a part's player-coloured silhouette.
void DrawPartMark(SDL_Renderer* r, PartType type, Vec2 center, Vec2 extent, f32 angle, Color fill,
                  bool isActive, const Theme& theme);

// Where to point at a screen point from inside area (shrunk by margin on every side): the point
// itself when it is in there, else the nearest spot on that edge with the way to the point.
struct PointerSpot {
    Vec2 position;
    Vec2 direction; // unit vector from position towards the target; straight down when inside
    bool isInside;
};
PointerSpot FindPointerSpot(SDL_FRect area, Vec2 target, f32 margin);
// "你" on a tag over a downward arrow in the player's colour; off screen, an arrow at the edge.
void DrawPlayerPointer(SDL_Renderer* r, const PointerSpot& spot, Color color, const Theme& theme,
                       const char* label = "你");

} // namespace nuts_bolts::game
