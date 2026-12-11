#pragma once

#include <SDL3/SDL.h>

#include <array>

#include "match/match.hpp"
#include "theme.hpp"
#include "view/arena_view.hpp"

namespace prosthetic::game {

// Impact stars over an event: a hard hit pops a star sticker with pencil speed lines and a
// "喀！"; a part breaking off pops a bigger one with "啪！". Fed from the match's EffectFeed.
struct ImpactLayer {
    struct Spark {
        Vec2 at; // world position
        f32 age; // seconds shown so far
        u32 seed;
        u8 player;
        bool broke;
    };

    std::array<Spark, 24> sparks{};
    u32 count = 0;
    u32 seen = 0; // EffectFeed serial taken so far

    // Forgets every spark and starts from the feed's newest serial (a new event).
    void reset(const EffectFeed& feed);
    void take(const EffectFeed& feed);
    void render(SDL_Renderer* r, const ArenaCamera& cam, const Theme& theme, f32 frameSeconds);
};

} // namespace prosthetic::game
