#pragma once

#include "Contest/ContestComponents.hpp"
#include "Core/Math.hpp"
#include "Ecs/Entity.hpp"
#include "Physics/PhysicsSystems.hpp"

namespace nuts_bolts::game {

// The pieces a contest's build function puts its playing field together from. Creation order is
// part of the simulation: the same calls in the same order replay the same contest.

// The ice mutator caps the friction of everything the level is built from (not hazards or the ball).
f32 GetGroundFriction(ecs::World& w, f32 friction);

// A static box that is part of the level; tangentSpeed != 0 makes it a conveyor belt.
ecs::Entity SpawnLevelBox(ecs::World& w, Vec2 center, Vec2 halfSize, f32 friction = 0.9f,
                          f32 tangentSpeed = 0.0f, f32 angle = 0.0f);

inline constexpr f32 PLATFORM_HALF_THICKNESS = 0.35f;
// Platform whose top surface is at y = top between x0 and x1 (the prototype's SpawnPlatform()).
ecs::Entity SpawnPlatform(ecs::World& w, f32 x0, f32 x1, f32 top, f32 conveyor = 0.0f);
// Slope whose top surface runs from (x0, y0) up to (x1, y1), resting on the platform below.
ecs::Entity SpawnRamp(ecs::World& w, Vec2 from, Vec2 to);
ecs::Entity SpawnWall(ecs::World& w, f32 x, f32 y0, f32 y1, f32 halfWidth = 0.5f);

// A hazard that MoveHazardSystem moves along path; its shapes are added by the caller.
ecs::Entity SpawnKinematicBody(ecs::World& w, Vec2 at, const KinematicPath& path);
void AddBox(b2BodyId body, Vec2 halfSize, Vec2 center, f32 friction, bool isSensor);
void AddCircle(b2BodyId body, f32 radius, Vec2 center, f32 friction);

} // namespace nuts_bolts::game
