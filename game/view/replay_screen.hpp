#pragma once

#include <SDL3/SDL.h>

#include <memory>

#include "arena/replay_arena.hpp"
#include "replay/input_log.hpp"
#include "theme.hpp"
#include "view/arena_view.hpp"

namespace nuts_bolts::game {

// Watches an input log re-simulate (layer 1 replay), checking every tick's state hash
// against the recording. Starts over a moment after the end.
struct ReplayScreen {
    SDL_Renderer* renderer;
    SDL_FRect screen;
    InputLog log;
    std::unique_ptr<Arena> arena;
    std::unique_ptr<ArenaView> view;
    u32 nextTick = 0;                    // recorded tick to run next
    u32 firstMismatchTick = kNoMismatch; // first tick whose hash differed
    f32 endHoldSeconds = 0.0f;           // seconds left showing the end before starting over

    ReplayScreen(SDL_Renderer* r, f32 width, f32 height, InputLog recorded);
    void step(f32 dt);
    void render(const Theme& theme, f32 alpha);

private:
    void restart();
};

} // namespace nuts_bolts::game
