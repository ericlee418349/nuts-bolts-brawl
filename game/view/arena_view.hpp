#pragma once

#include <SDL3/SDL.h>

#include <vector>

#include "ecs/entity.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "parts/part_catalog.hpp"
#include "physics/physics_components.hpp"
#include "theme.hpp"

namespace prosthetic::game {

struct Arena;

// The view World of one arena pane. Every simulated body with a Pose gets a view entity
// that keeps the last two poses; drawing interpolates between them, so the arena can be
// shown at any frame rate. Reads the arena, never writes it.

enum class VisualKind : u8 { Core, Part, Terrain, Debris, Prop, Ball };

struct PoseSnapshot {
    physics::Pose previous;
    physics::Pose current;
};

// What a body looks like, refreshed every sync (a part turns into debris when it breaks).
struct BodyVisual {
    VisualKind kind;
    PartType type;
    u8 player;
    u8 active;
    f32 stress;
    Vec2 halfSize; // terrain and props: box half size; circle props use halfSize.x as radius
    u8 round;      // prop is a circle
};

// Links a view entity to its simulation entity.
struct MirrorOf {
    ecs::Entity id;
    u8 seen; // found in the simulation this sync
};

// Singleton: the arena this view mirrors and where it draws.
struct ArenaViewSource {
    Arena* arena;
    u64 syncedTick;
    std::vector<ecs::Entity> byIndex; // simulation entity index -> view entity
    std::vector<ecs::Entity> dead;    // scratch list of view entities to drop
};

// Singleton: screen rectangle, world-to-screen mapping and the theme to draw with.
struct ArenaCamera {
    SDL_FRect pane;
    Vec2 center; // world point at the middle of the pane
    f32 pixelsPerUnit;
    ecs::Entity follow; // simulation entity to follow (null: stay)
    Vec2 followOffset;
    f32 alpha; // interpolation between snapshots this frame
};

struct ArenaView {
    ecs::World world;
    ecs::Scheduler scheduler;
    SDL_Renderer* renderer;

    ArenaView(SDL_Renderer* r, Arena& arena, SDL_FRect pane, f32 pixelsPerUnit);
    ArenaView(const ArenaView&) = delete;
    ArenaView& operator=(const ArenaView&) = delete;

    // Re-targets the view (a new arena after an event change); drops all mirrored bodies.
    void setArena(Arena& arena);
    void setPane(SDL_FRect pane, f32 pixelsPerUnit);
    void follow(ecs::Entity simulationEntity, Vec2 offset = {});
    // Stops following and eases the camera towards showing the world rectangle [lo, hi]
    // (snap: jump there at once). Zoom stays within [minPpu, maxPpu].
    void frame(Vec2 lo, Vec2 hi, f32 minPpu, f32 maxPpu, bool snap = false);
    // Syncs, then draws the arena into the pane with the given interpolation.
    void render(f32 alpha, const Theme& theme);

    ArenaCamera& camera();
    // World point to screen pixels for overlays.
    Vec2 toScreen(Vec2 world);
};

} // namespace prosthetic::game
