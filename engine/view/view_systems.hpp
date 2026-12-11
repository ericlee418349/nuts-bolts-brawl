#pragma once

#include "core/math.hpp"
#include "ecs/scheduler.hpp"
#include "view/view_components.hpp"

namespace prosthetic::view {

// Platform-independent view systems and helpers; nothing here touches SDL, so it is tested
// directly. platform/render_systems.hpp adds the drawing on top.

// Records a new simulation position. A jump longer than snapDistance (a teleport, a respawn
// or wrapping around the arena) snaps instead of sliding across the screen.
void pushSnapshot(SimulationSnapshot& s, Vec2 next, f32 snapDistance);

// Linear blend of the two snapshots; alpha is clamped to [0, 1].
Vec2 interpolate(const SimulationSnapshot& s, f32 alpha);

// World units to pixels for this camera.
Vec2 worldToScreen(const Camera& camera, Vec2 world);

// ViewPhase::Animate: RenderTransform = interpolate(SimulationSnapshot, FrameTiming.alpha).
void interpolateSystem(ecs::World& w, const ecs::TickContext& ctx);

// Call before each tick of the view World: records how many simulation ticks have completed
// (SimulationSource.tick) and how far this frame is towards the next one (FrameTiming.alpha).
void beginViewFrame(ecs::World& w, u64 simulationTick, f32 alpha);

} // namespace prosthetic::view
