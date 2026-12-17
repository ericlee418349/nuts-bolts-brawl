#pragma once

#include <SDL3/SDL.h>

#include <string>
#include <string_view>

#include "core/types.hpp"
#include "theme.hpp"

namespace nuts_bolts::game {

// A screen change: a sheet of kraft paper with a title card covers the screen for
// TRANSITION_HOLD seconds, then slides off to the left over TRANSITION_SLIDE seconds,
// uncovering the new screen.
inline constexpr f32 TRANSITION_HOLD = 0.2f;
inline constexpr f32 TRANSITION_SLIDE = 0.45f;

// How far the sheet has slid off, 0 (covering) to 1 (gone), age seconds after the start.
f32 GetTransitionSlide(f32 ageSeconds);

struct Transition {
    std::string title;
    f32 ageSeconds = TRANSITION_HOLD + TRANSITION_SLIDE; // idle

    void Start(std::string_view text);
    bool IsActive() const { return ageSeconds < TRANSITION_HOLD + TRANSITION_SLIDE; }
    // Draws the sheet over screen (nothing when idle) and moves it on by frameSeconds.
    void Draw(SDL_Renderer* r, SDL_FRect screen, const Theme& theme, f32 frameSeconds);
};

} // namespace nuts_bolts::game
