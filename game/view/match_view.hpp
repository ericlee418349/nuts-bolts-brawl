#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <memory>

#include "bench/bench.hpp"
#include "match/match.hpp"
#include "theme.hpp"
#include "view/arena_view.hpp"

namespace prosthetic::game {

// Event marks drawn over the arena: the bridge's finish band and flags, the heist goals,
// the ring's hub.
void drawEventDecor(SDL_Renderer* r, ArenaView& view, ecs::World& arena, const Theme& theme);
// Where the camera looks: the whole field for the ring and heist, the pack on the bridge.
void frameEvent(ArenaView& view, ecs::World& arena, bool snap);

// The build bench as a 2x2 split screen: one ArenaView per player following its test rig,
// with the bench HUD on top. Re-targets itself when a new bench is opened.
struct BenchPanes {
    std::array<std::unique_ptr<ArenaView>, kMaxContestants> views;
    std::array<u64, kMaxContestants> boundSerial{}; // Arena::serial each view shows

    void render(SDL_Renderer* r, BuildBench& bench, u32 players, SDL_FRect area, f32 alpha,
                const Theme& theme);
};

// Draws whatever the match is doing: lobby, build panes, the event with its HUD and
// announcements, round results and final standings. Reads the match, never writes it.
struct MatchView {
    struct Banner {
        char text[48];
        Color color;
        f32 age; // seconds shown so far
    };

    SDL_Renderer* renderer;
    SDL_FRect screen;
    BenchPanes bench;
    std::unique_ptr<ArenaView> event;
    u64 eventSerial = 0; // Arena::serial the event view shows
    u32 seenSerial = 0;
    std::array<Banner, 4> banners{};
    u32 bannerCount = 0;

    MatchView(SDL_Renderer* r, f32 width, f32 height);
    void render(MatchFlow& match, const Theme& theme, const Captions& captions, f32 alpha, f32 frameSeconds);

private:
    void renderEvent(MatchFlow& match, const Theme& theme, f32 alpha, f32 frameSeconds);
};

} // namespace prosthetic::game
