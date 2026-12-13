#pragma once

#include <SDL3/SDL.h>

#include <memory>

#include "match/match.hpp"
#include "sandbox/arena.hpp"
#include "theme.hpp"
#include "view/arena_view.hpp"

namespace prosthetic::game {

// The Highlight phase on screen: re-simulates the finished event from its input log in a
// private arena (the match's own arena is never stepped again), catches up to the picked
// window a few hundred ticks a frame, then plays the window at kHighlightSpeed with a film
// strip look, a caption and a ring round the player the moment is about (ADR 0013).
struct HighlightView {
    std::unique_ptr<Arena> arena;
    std::unique_ptr<ArenaView> view;
    u32 shownSerial = 0; // HighlightReel::serial being shown
    u32 next = 0;        // recorded tick to run next
    f32 ticksOwed = 0.0f;
    f32 time = 0.0f; // seconds since the window started playing
    bool framed = false;
    // What the replayed ticks did, for the sound (fx/listenReplay). Only playback ticks go in,
    // never the catch-up, and the serial keeps counting across highlights.
    SoundFeed sounds;

    void render(SDL_Renderer* r, MatchFlow& match, SDL_FRect screen, const Theme& theme, f32 frameSeconds);
};

} // namespace prosthetic::game
