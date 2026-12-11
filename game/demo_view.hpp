#pragma once

#include <SDL3/SDL.h>

#include <vector>

#include "core/types.hpp"
#include "demo_theme.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"

namespace prosthetic::game {

// The view World of the demo: one view entity per simulated entity plus the arena outline.
// Each rendered frame it copies positions out of the simulation World (read-only),
// interpolates between the last two ticks and draws. Nothing flows back into the simulation.

// View-side state of a player avatar, copied from the simulation's PlayerInput each tick.
struct PlayerAvatar {
    u8 player;
    u8 buttons; // InputFrame::buttons of the latest tick
};

// Singleton: view entity for each simulation entity index (null if none yet), and the
// simulation tick the snapshots were last taken at.
struct SimulationToView {
    std::vector<ecs::Entity> byIndex;
    u64 syncedTick = kNeverSynced;
    static constexpr u64 kNeverSynced = ~u64{0};
};

// Singleton: the theme asset this view follows, and the copy last applied to the sprites.
struct ThemeLink {
    ecs::World* assets;
    ecs::Entity asset;
    u32 appliedVersion;
    DemoTheme theme;
};

// Tag: the arena outline.
struct ArenaOutline {};

struct DemoView {
    ecs::World world;
    ecs::Scheduler scheduler;

    // assets/themeAsset: the asset World and its DemoTheme entity (see game_assets.hpp).
    DemoView(SDL_Renderer* renderer, ecs::World& simulation, ecs::World& assets, ecs::Entity themeAsset,
             f32 viewportW, f32 viewportH);
    // Syncs from the simulation (after simulationTick ticks), interpolates by alpha and draws.
    void render(u64 simulationTick, f32 alpha);
};

} // namespace prosthetic::game
