#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <memory>

#include "bench/bench.hpp"
#include "match/match.hpp"
#include "theme.hpp"
#include "view/arena_view.hpp"
#include "view/click_zones.hpp"
#include "view/impact_layer.hpp"

namespace prosthetic::game {

// Event marks drawn over the arena: the bridge's finish band and flags, the heist goals,
// the ring's hub.
void drawEventDecor(SDL_Renderer* r, ArenaView& view, ecs::World& arena, const Theme& theme);
// Where the camera looks: the whole field for the ring and heist, the pack on the bridge.
void frameEvent(ArenaView& view, ecs::World& arena, bool snap);

// One player's build bench filling area: an ArenaView following the test rig, with the bench
// HUD and its controls on top. Re-targets itself when a new bench is opened.
struct BenchPane {
    std::unique_ptr<ArenaView> view;
    u64 boundSerial = 0; // Arena::serial the view shows

    void render(SDL_Renderer* r, BuildBench& bench, u32 player, SDL_FRect area, f32 alpha, const Theme& theme,
                ClickZones& zones);
};

// Draws whatever the match is doing: the person's bench, the event with its HUD and
// announcements, round results, the market, the awards and the final standings. Reads the
// match, never writes it; what can be clicked goes into zones, which the caller turns into
// MatchFlow::command calls.
struct MatchView {
    struct Banner {
        char text[48];
        Color color;
        f32 age; // seconds shown so far
    };

    SDL_Renderer* renderer;
    SDL_FRect screen;
    BenchPane bench;
    ClickZones zones;
    std::unique_ptr<ArenaView> event;
    u64 eventSerial = 0; // Arena::serial the event view shows
    u32 seenSerial = 0;
    std::array<Banner, 4> banners{};
    ImpactLayer impacts;
    u32 bannerCount = 0;

    MatchView(SDL_Renderer* r, f32 width, f32 height);
    void render(MatchFlow& match, const Theme& theme, f32 alpha, f32 frameSeconds);

private:
    void renderEvent(MatchFlow& match, const Theme& theme, f32 alpha, f32 frameSeconds);
};

} // namespace prosthetic::game
