#include "event/level_builder.hpp"

#include <algorithm>
#include <cmath>

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "level/level_components.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

} // namespace

f32 getGroundFriction(ecs::World& w, f32 friction) {
    if (getContestClock(w).mutator != Mutator::Ice) {
        return friction;
    }
    return std::min(friction, getActiveTuning(w).mutators.iceFriction);
}

ecs::Entity spawnLevelBox(ecs::World& w, Vec2 center, Vec2 halfSize, f32 friction, f32 tangentSpeed,
                          f32 angle) {
    return spawnStaticBox(
        w, StaticBoxDef{center, halfSize, getGroundFriction(w, friction), tangentSpeed, angle});
}

ecs::Entity spawnPlatform(ecs::World& w, f32 x0, f32 x1, f32 top, f32 conveyor) {
    return spawnLevelBox(w, Vec2{(x0 + x1) * 0.5f, top - kPlatformHalfThickness},
                         Vec2{(x1 - x0) * 0.5f, kPlatformHalfThickness}, 0.9f, conveyor);
}

ecs::Entity spawnRamp(ecs::World& w, Vec2 from, Vec2 to) {
    const Vec2 d{to.x - from.x, to.y - from.y};
    const f32 length = std::sqrt(d.x * d.x + d.y * d.y);
    const Vec2 down{d.y / length * kPlatformHalfThickness, -d.x / length * kPlatformHalfThickness};
    return spawnLevelBox(w, Vec2{(from.x + to.x) * 0.5f + down.x, (from.y + to.y) * 0.5f + down.y},
                         Vec2{length * 0.5f, kPlatformHalfThickness}, 0.9f, 0.0f, std::atan2(d.y, d.x));
}

ecs::Entity spawnWall(ecs::World& w, f32 x, f32 y0, f32 y1, f32 halfWidth) {
    return spawnLevelBox(w, Vec2{x, (y0 + y1) * 0.5f}, Vec2{halfWidth, (y1 - y0) * 0.5f});
}

ecs::Entity spawnKinematicBody(ecs::World& w, Vec2 at, const KinematicPath& path) {
    const ecs::Entity e = w.spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_kinematicBody;
    bd.position = physics::toB2(at);
    bd.userData = physics::toUserData(e);
    const b2BodyId body = b2CreateBody(ecs::getSingleton<physics::PhysicsWorld>(w).id, &bd);
    w.add<RigidBody>(e, RigidBody{body});
    w.add<Pose>(e, physics::readPose(body));
    w.add<KinematicPath>(e, path);
    return e;
}

void addBox(b2BodyId body, Vec2 halfSize, Vec2 center, f32 friction, bool isSensor) {
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.material.friction = friction;
    sd.isSensor = isSensor;
    const b2Polygon box = b2MakeOffsetBox(halfSize.x, halfSize.y, physics::toB2(center), b2Rot_identity);
    b2CreatePolygonShape(body, &sd, &box);
}

void addCircle(b2BodyId body, f32 radius, Vec2 center, f32 friction) {
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.material.friction = friction;
    const b2Circle circle{physics::toB2(center), radius};
    b2CreateCircleShape(body, &sd, &circle);
}

} // namespace nuts_bolts::game
