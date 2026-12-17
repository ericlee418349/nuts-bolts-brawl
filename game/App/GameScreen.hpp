#pragma once

#include <SDL3/SDL.h>

#include <memory>
#include <span>

#include "App/AppConfig.hpp"
#include "App/ScreenInput.hpp"
#include "Bench/BuildBench.hpp"
#include "Core/InputFrame.hpp"
#include "Match/MatchFlow.hpp"
#include "View/MatchView.hpp"
#include "View/ReplayScreen.hpp"

namespace nuts_bolts::app {

// What the window shows: a match (build, contests, results), a replay, or just the person's
// build bench.
struct GameScreen {
    std::unique_ptr<game::ReplayScreen> replay;
    std::unique_ptr<game::MatchFlow> match;
    std::unique_ptr<game::BuildBench> bench;
    game::MatchView view;
    game::BenchPane pane;
    game::ClickZones benchZones; // the bench's controls (a match keeps its own)
    u64 tuningHash = 0;
    u32 tuningVersion = 0;
    // The fixed step the window loop runs at: physics.tickHz when the program started (or the
    // replay's). A saved tuning.json cannot change it; everything else it can.
    f32 tickHz = 60.0f;

    GameScreen(SDL_Renderer* r, const WindowedOptions& opt, const game::Tuning& tuning, u32 version);

    void Step(std::span<const InputFrame> frames);
    // A saved tuning.json reaches the bench at once (rebuilt) and a match at its next round;
    // a running contest keeps its numbers, and so does a replay.
    void Retune(const game::Tuning& saved, u32 version);
    // Turns clicks on last frame's controls and the screen shortcuts into requests. A gamepad's
    // Start joins the match on the first contest card (the pad goes to the new seat), else confirms.
    void HandleInput(const ScreenInput& in, InputContext& input);
    void SendRequest(const game::MatchRequest& request);
    // The person's bench player while a bench is open, else nullptr.
    const game::BenchPlayer* FindPersonBench();
    void ShareBlueprint(bool shouldCopy);
    // Every person after 1P without a gamepad gets the next free connected one (--players, or a
    // pad plugged in late).
    void SeatGamepads(InputContext& input);
    void Render(SDL_Renderer* r, f32 alpha, f32 frameSeconds, const game::Theme& theme);
};

} // namespace nuts_bolts::app
