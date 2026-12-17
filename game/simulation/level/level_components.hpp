#pragma once

#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/entity.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// What every playing field is built from, in a contest or on the test-drive level.

// Tag: static level geometry; StaticBox gives its drawn shape.
struct Terrain {};
struct StaticBox {
    Vec2 halfSize;
    f32 angle;
};

void registerLevelComponents(ecs::World& w);

struct StaticBoxDef {
    Vec2 center;
    Vec2 halfSize;
    f32 friction = 0.9f;
    f32 tangentSpeed = 0.0f; // not 0: a conveyor belt
    f32 angle = 0.0f;
};
// Adds a static box to the level.
ecs::Entity spawnStaticBox(ecs::World& w, const StaticBoxDef& def);

} // namespace nuts_bolts::game
