#pragma once

#include <SDL3/SDL.h>

#include <vector>

#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"
#include "view/view_components.hpp"

namespace prosthetic::ecs {
class World;
}

namespace prosthetic::platform {

// SDL half of the view World: the render target singleton and the systems that draw the
// view components. Steady-state frames do not allocate (the rect batch is reserved once).

// Singleton: where the view World draws this frame.
struct RenderTarget {
    SDL_Renderer* renderer;
    view::Color clearColor;
};

// Singleton: reusable vertex storage for batched rectangles.
struct RectBatch {
    std::vector<SDL_FRect> rects;
};

void registerRenderComponents(ecs::World& w);

// Spawns RenderTarget and a RectBatch reserved for rectCapacity rectangles.
void spawnRenderSingletons(ecs::World& w, SDL_Renderer* renderer, view::Color clearColor, u32 rectCapacity);

// ViewPhase::Draw, added first: clears the frame.
void clearSystem(ecs::World& w, const ecs::TickContext& ctx);
// ViewPhase::Draw: draws RectSprite and CircleSprite at RenderTransform, layer by layer.
// Consecutive filled rects of one colour go out in a single SDL call.
void drawSpritesSystem(ecs::World& w, const ecs::TickContext& ctx);

// Adds clearSystem and drawSpritesSystem, plus view::interpolateSystem in Animate.
void addRenderSystems(ecs::Scheduler& s);

// The RenderTarget and Camera singletons, for game-side draw systems. Assert if missing.
RenderTarget& renderTarget(ecs::World& w);
const view::Camera& camera(ecs::World& w);

// Immediate-mode circle helpers (screen pixels). Vertex data lives on the stack.
void drawCircle(SDL_Renderer* r, Vec2 center, f32 radius, SDL_FColor color);
void fillCircle(SDL_Renderer* r, Vec2 center, f32 radius, SDL_FColor color);

inline SDL_FColor toSdl(view::Color c) {
    return SDL_FColor{c.r, c.g, c.b, c.a};
}

} // namespace prosthetic::platform
