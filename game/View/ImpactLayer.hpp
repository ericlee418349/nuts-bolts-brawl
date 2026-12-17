#pragma once

#include <SDL3/SDL.h>

#include <array>

#include "Match/MatchFlow.hpp"
#include "Theme.hpp"
#include "View/ArenaView.hpp"

namespace nuts_bolts::game {

// Impact stars over a contest: a hard hit pops a star sticker with pencil speed lines and a
// "喀！"; a part breaking off pops a bigger one with "啪！". Fed from the match's EffectFeed.
struct ImpactLayer {
    struct ImpactSpark {
        Vec2 position;  // world position
        f32 ageSeconds; // seconds shown so far
        u32 seed;
        u8 player;
        bool isBreak;
    };

    std::array<ImpactSpark, 24> sparks{};
    u32 count = 0;
    u32 seenSerial = 0; // EffectFeed serial taken so far

    // Forgets every spark and starts from the feed's newest serial (a new contest).
    void Reset(const EffectFeed& feed);
    void TakeImpacts(const EffectFeed& feed);
    void Render(SDL_Renderer* r, const ArenaCamera& cam, const Theme& theme, f32 frameSeconds);
};

} // namespace nuts_bolts::game
