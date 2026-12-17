#pragma once

#include <optional>

#include <SDL3/SDL.h>

#include <array>
#include <span>
#include <vector>

#include "ecs/entity.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "level/level_components.hpp"
#include "parts/part_catalog.hpp"
#include "physics/physics_components.hpp"
#include "theme.hpp"
#include "view/body_visual.hpp"

namespace nuts_bolts::game {

struct Arena;

// The view World of one arena pane. Every simulated body with a Pose gets a view entity
// that keeps the last two poses; drawing interpolates between them, so the arena can be
// shown at any frame rate. Reads the arena, never writes it.

struct PoseSnapshot {
    physics::Pose previous;
    physics::Pose current;
};

// Links a view entity to its simulation entity.
struct MirrorOf {
    ecs::Entity id;
    u8 isSeen; // found in the simulation this sync
};

// Singleton: the arena this view mirrors and where it draws.
struct ArenaViewSource {
    Arena* arena;
    u64 syncedTick;
    std::vector<ecs::Entity> byIndex;     // simulation entity index -> view entity
    std::vector<ecs::Entity> deadVisuals; // scratch list of view entities to drop
};

// Singleton: screen rectangle, world-to-screen mapping and the theme to draw with.
struct ArenaCamera {
    SDL_FRect pane;
    Vec2 center; // world point at the middle of the pane
    f32 pixelsPerUnit;
    ecs::Entity follow; // simulation entity to follow (null: stay)
    Vec2 followOffset;
    f32 alpha;                       // interpolation between the last two ticks this frame
    f32 frameSeconds = 1.0f / 60.0f; // how long this frame shows: camera easing is per second, not per frame
};

// The share of the remaining distance an easing closes in `seconds`, given the share it
// closes in one 60 Hz frame. A late frame then catches up as far as the frames it
// replaced would have, so a dropped frame reads as a skip, not a lurch.
f32 ComputeEaseShare(f32 perFrameAt60, f32 seconds);

// Shortest-way interpolation between two poses.
physics::Pose LerpPose(const physics::Pose& a, const physics::Pose& b, f32 t);
// World point to screen pixels for a camera.
Vec2 WorldToScreen(const ArenaCamera& cam, Vec2 p);
// Draws one body: its shapes at pose, coloured by look (a core also gets eyes).
void DrawBody(SDL_Renderer* r, const ArenaCamera& cam, const physics::Pose& pose, const BodyVisual& look,
              std::span<const ShapeDesc> shapes, const Theme& theme);
// Draws a ghost (a translucent sheet in its player's colour) centred at a screen point.
void DrawGhostSheet(SDL_Renderer* r, Vec2 at, f32 pixelsPerUnit, Color color, const Theme& theme);
// Body kinds in drawing order, back to front.
inline constexpr std::array<VisualType, 6> DRAW_ORDER{VisualType::Terrain, VisualType::Prop,
                                                      VisualType::Debris,  VisualType::Part,
                                                      VisualType::Core,    VisualType::Ball};

struct ArenaView {
    ecs::World world;
    ecs::Scheduler scheduler;
    SDL_Renderer* renderer;
    bool hasPaper = true; // draws the kraft paper behind the bodies (off: whatever is there shows)

    ArenaView(SDL_Renderer* r, Arena& arena, SDL_FRect pane, f32 pixelsPerUnit);
    ArenaView(const ArenaView&) = delete;
    ArenaView& operator=(const ArenaView&) = delete;

    // Re-targets the view (a new arena after a contest change); drops all mirrored bodies.
    void SetArena(Arena& arena);
    void SetPane(SDL_FRect pane, f32 pixelsPerUnit);
    void Follow(ecs::Entity simulationEntity, Vec2 offset = {});
    // Stops following and eases the camera towards showing the world rectangle [lo, hi]
    // (shouldSnap: jump there at once). Zoom stays within [minPpu, maxPpu].
    void FrameArea(Vec2 lo, Vec2 hi, f32 minPpu, f32 maxPpu, bool shouldSnap = false);
    // Mirrors the arena's latest tick and sets this frame's interpolation and length. render
    // calls it too; call it first when overlays need GetSmoothPosition before drawing.
    void Sync(f32 alpha, f32 frameSeconds);
    // Syncs, then draws the arena into the pane with the given interpolation.
    void Render(f32 alpha, const Theme& theme);
    // Where a simulated body is drawn this frame (interpolated between its last two ticks),
    // so overlays sit on the body instead of a tick ahead of it. Empty if not mirrored.
    std::optional<Vec2> GetSmoothPosition(ecs::Entity simulationEntity);

    ArenaCamera& Camera();
    // World point to screen pixels for overlays.
    Vec2 ToScreen(Vec2 world);
};

} // namespace nuts_bolts::game
