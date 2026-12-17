#pragma once

#include <SDL3/SDL.h>

#include <string>
#include <string_view>

#include "core/types.hpp"
#include "theme.hpp"

namespace nuts_bolts::game {

// A screen change: a sheet of kraft paper with a title card covers the screen for
// kTransitionHold seconds, then slides off to the left over kTransitionSlide seconds,
// uncovering the new screen.
inline constexpr f32 kTransitionHold = 0.2f;
inline constexpr f32 kTransitionSlide = 0.45f;

// How far the sheet has slid off, 0 (covering) to 1 (gone), age seconds after the start.
f32 getTransitionSlide(f32 ageSeconds);

struct Transition {
    std::string title;
    f32 ageSeconds = kTransitionHold + kTransitionSlide; // idle

    void start(std::string_view text);
    bool isActive() const { return ageSeconds < kTransitionHold + kTransitionSlide; }
    // Draws the sheet over screen (nothing when idle) and moves it on by frameSeconds.
    void draw(SDL_Renderer* r, SDL_FRect screen, const Theme& theme, f32 frameSeconds);
};

} // namespace nuts_bolts::game
