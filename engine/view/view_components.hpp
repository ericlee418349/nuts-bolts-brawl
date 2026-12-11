#pragma once

#include "core/color.hpp"
#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/entity.hpp"

namespace prosthetic::ecs {
class World;
}

namespace prosthetic::view {

// Components of the view World: what is on screen and where. The simulation World never
// sees any of this; a game-side sync system copies simulation state into SimulationSnapshot
// once per rendered frame, and the view systems turn it into pixels. Rendering can therefore
// run at any frame rate, interpolate between ticks and keep its own effects, without
// touching the simulation hash (spec 2.2).

// Phases of the view World, run once per rendered frame.
enum class ViewPhase : u8 {
    Sync,    // copy simulation state into snapshots, spawn and despawn view entities
    Animate, // interpolate snapshots into RenderTransform, update view-only effects
    Draw,    // issue draw calls (platform/render_systems.hpp)
    Count
};

using Color = prosthetic::Color;

// The two most recent simulation positions of a view entity, in world units.
struct SimulationSnapshot {
    Vec2 previous;
    Vec2 current;
};

// Where the entity is drawn this frame, in world units (output of interpolateSystem).
struct RenderTransform {
    Vec2 position;
};

// Shapes, sized in world units. Entities without a DrawLayer use layer 0.
struct CircleSprite {
    f32 radius;
    Color color;
    bool filled;
};

struct RectSprite {
    Vec2 size; // full width and height, centred on the RenderTransform
    Color color;
    bool filled;
};

struct DrawLayer {
    u8 value; // drawn in ascending order; kDrawLayerCount layers
};
inline constexpr u8 kDrawLayerCount = 4;

// Links a view entity to the simulation entity it mirrors.
struct SimulationEntity {
    ecs::Entity id;
};

// Singleton: the simulation World this view mirrors, and how many ticks it has completed.
// Sync systems read it; only they may look at the simulation, and only to read.
struct SimulationSource {
    ecs::World* world;
    u64 tick;
};

// Singleton: maps world units to pixels. +y is up in the world and down on screen.
struct Camera {
    Vec2 center;       // world point shown at the middle of the viewport
    f32 pixelsPerUnit; // zoom
    Vec2 viewport;     // size in pixels
};

// Singleton: how far the frame is between the last two simulation ticks.
struct FrameTiming {
    f32 alpha; // 0 = previous snapshot, 1 = current snapshot
};

void registerViewComponents(ecs::World& w);

// Spawns the Camera, FrameTiming and SimulationSource singletons.
void spawnViewSingletons(ecs::World& w, const Camera& camera, ecs::World& simulation);

} // namespace prosthetic::view
