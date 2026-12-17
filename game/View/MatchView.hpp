#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <memory>

#include "Bench/BuildBench.hpp"
#include "Match/MatchFlow.hpp"
#include "Theme.hpp"
#include "View/ArenaView.hpp"
#include "View/BenchOverlay.hpp"
#include "View/BriefView.hpp"
#include "View/ClickZones.hpp"
#include "View/HighlightView.hpp"
#include "View/ImpactLayer.hpp"
#include "View/Transition.hpp"

namespace nuts_bolts::game {

// Contest marks drawn over the arena: the bridge's finish band and flags, the heist goals,
// the ring's hub.
void DrawContestDecor(SDL_Renderer* r, ArenaView& view, ecs::World& arena, const Theme& theme);
// Where the camera looks: the whole field for the ring and heist, the pack on the bridge.
// Points the camera at a contest. On the bridge, with a focus seat whose rig is on the field,
// only rigs within FOCUS_REACH of it are framed, so the person's rig stays big enough to read.
void FrameContest(ArenaView& view, ecs::World& arena, bool shouldSnap,
                  std::optional<u8> focus = std::nullopt);

// Draws whatever the match is doing in the workshop style: the contest card, the person's bench,
// the contest with its HUD and announcements, round results, the market, the awards and the
// final standings, with a paper transition between screens. Reads the match, never writes it;
// what can be clicked goes into zones, which the caller turns into MatchFlow::PushRequest calls.
struct MatchView {
    struct Banner {
        char text[96];
        Color color;
        f32 ageSeconds; // seconds shown so far
    };

    SDL_Renderer* renderer;
    SDL_FRect screen;
    BenchPane bench;
    BriefView brief;
    Transition transition;
    MatchPhase shownPhase = MatchPhase::Count; // the phase drawn last frame
    ClickZones zones;
    std::unique_ptr<ArenaView> contestView;
    u64 contestArenaSerial = 0; // Arena::serial the contest view shows
    u32 seenSerial = 0;
    std::array<Banner, 4> banners{};
    ImpactLayer impacts;
    u32 bannerCount = 0;
    HighlightView highlight; // the Highlight phase (Claude's View/HighlightView)

    MatchView(SDL_Renderer* r, f32 width, f32 height);
    void Render(MatchFlow& match, const Theme& theme, f32 alpha, f32 frameSeconds);

private:
    void RenderContest(MatchFlow& match, const Theme& theme, f32 alpha, f32 frameSeconds);
};

} // namespace nuts_bolts::game
