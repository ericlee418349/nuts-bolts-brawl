#pragma once

#include <box2d/box2d.h>

#include <vector>

#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/entity.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::physics {

// Components of the physics layer. Box2D v3 identifies bodies, shapes and joints by small
// value ids, which fits the handle-based design: components hold ids, never pointers, and
// Box2D's user data holds the owning Entity's bits (toUserData), so contact events map back
// to entities without a lookup table.

// Singleton: the Box2D world this ECS World simulates, owned by a PhysicsWorldOwner.
struct PhysicsWorld {
    b2WorldId id;
    i32 subSteps; // Box2D sub-steps per tick (spec 2.2: 4)
};

// A Box2D body owned by this entity. Destroy it with destroyBody() before the entity.
struct RigidBody {
    b2BodyId id;
};

// Where the body was after the last physics step, read back once per tick so the rest of
// the simulation, the state hash and the view never call into Box2D for positions.
struct Pose {
    Vec2 position;
    f32 angle; // radians, counter-clockwise
};

// One contact that started this step with an approach speed above the world's hit
// threshold. a and b are the entities whose bodies touched (null if a body has none).
struct HitEvent {
    ecs::Entity a;
    ecs::Entity b;
    b2ShapeId shapeA;
    b2ShapeId shapeB;
    Vec2 point;
    Vec2 normal; // from a to b
    f32 approachSpeed;
};

// Singleton: events of the latest step. Cleared at the start of every step; capacity is
// reserved up front so steady-state ticks do not allocate.
struct PhysicsEvents {
    std::vector<HitEvent> hits;
};

void registerPhysicsComponents(ecs::World& w);

// Entity <-> Box2D user data. The null entity maps to nullptr.
void* toUserData(ecs::Entity e);
ecs::Entity getEntityFromUserData(void* data);
ecs::Entity getBodyEntity(b2BodyId body);
ecs::Entity getBodyEntity(b2ShapeId shape);

inline Vec2 toVec2(b2Vec2 v) {
    return Vec2{v.x, v.y};
}
inline b2Vec2 toB2(Vec2 v) {
    return b2Vec2{v.x, v.y};
}

} // namespace nuts_bolts::physics
