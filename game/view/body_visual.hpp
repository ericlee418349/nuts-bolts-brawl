#pragma once

#include <array>
#include <span>

#include <box2d/box2d.h>

#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/entity.hpp"
#include "ecs/world.hpp"
#include "level/level_components.hpp"
#include "parts/part_catalog.hpp"

namespace nuts_bolts::game {

// How the view draws a simulated body: what it is (from its components) and its collision
// shapes (read from Box2D, never written).

enum class VisualType : u8 { Core, Part, Terrain, Debris, Prop, Ball };

// What a body looks like (a part turns into debris when it breaks).
struct BodyVisual {
    VisualType visualType;
    PartType partType;
    u8 player;
    u8 isActive;
    f32 stress;
    u8 round; // 2: a kinematic hazard
};

// One collision shape in body space, as drawn.
inline constexpr u32 MAX_SHAPE_POINTS = 8;
inline constexpr u32 MAX_BODY_SHAPES = 8;
struct ShapeDesc {
    std::array<Vec2, MAX_SHAPE_POINTS> points{}; // polygon outline
    Vec2 center{};                               // circle
    f32 radius = 0.0f;                           // circle (0: polygon)
    u8 count = 0;                                // polygon points
    u8 sensor = 0;
};

// Classifies a simulated body for drawing.
BodyVisual DescribeBody(ecs::World& sim, ecs::Entity e, b2BodyId body);
// Copies the body's shapes into out (at most out.size()); returns how many.
u32 CaptureShapes(b2BodyId body, std::span<ShapeDesc> out);

} // namespace nuts_bolts::game
