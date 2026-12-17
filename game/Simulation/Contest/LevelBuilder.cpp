#include "Contest/LevelBuilder.hpp"

#include <algorithm>
#include <cmath>

#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Level/LevelComponents.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigUtil.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

} // namespace

f32 GetGroundFriction(ecs::World& w, f32 friction) {
    if (GetContestClock(w).mutator != Mutator::Ice) {
        return friction;
    }
    return std::min(friction, GetActiveTuning(w).mutators.iceFriction);
}

ecs::Entity SpawnLevelBox(ecs::World& w, Vec2 center, Vec2 halfSize, f32 friction, f32 tangentSpeed,
                          f32 angle) {
    return SpawnStaticBox(
        w, StaticBoxDef{center, halfSize, GetGroundFriction(w, friction), tangentSpeed, angle});
}

ecs::Entity SpawnPlatform(ecs::World& w, f32 x0, f32 x1, f32 top, f32 conveyor) {
    return SpawnLevelBox(w, Vec2{(x0 + x1) * 0.5f, top - PLATFORM_HALF_THICKNESS},
                         Vec2{(x1 - x0) * 0.5f, PLATFORM_HALF_THICKNESS}, 0.9f, conveyor);
}

ecs::Entity SpawnRamp(ecs::World& w, Vec2 from, Vec2 to) {
    const Vec2 d{to.x - from.x, to.y - from.y};
    const f32 length = std::sqrt(d.x * d.x + d.y * d.y);
    const Vec2 down{d.y / length * PLATFORM_HALF_THICKNESS, -d.x / length * PLATFORM_HALF_THICKNESS};
    return SpawnLevelBox(w, Vec2{(from.x + to.x) * 0.5f + down.x, (from.y + to.y) * 0.5f + down.y},
                         Vec2{length * 0.5f, PLATFORM_HALF_THICKNESS}, 0.9f, 0.0f, std::atan2(d.y, d.x));
}

ecs::Entity SpawnWall(ecs::World& w, f32 x, f32 y0, f32 y1, f32 halfWidth) {
    return SpawnLevelBox(w, Vec2{x, (y0 + y1) * 0.5f}, Vec2{halfWidth, (y1 - y0) * 0.5f});
}

ecs::Entity SpawnKinematicBody(ecs::World& w, Vec2 at, const KinematicPath& path) {
    const ecs::Entity e = w.Spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_kinematicBody;
    bd.position = physics::ToB2(at);
    bd.userData = physics::ToUserData(e);
    const b2BodyId body = b2CreateBody(ecs::GetSingleton<physics::PhysicsWorld>(w).id, &bd);
    w.Add<RigidBody>(e, RigidBody{body});
    w.Add<Pose>(e, physics::ReadPose(body));
    w.Add<KinematicPath>(e, path);
    return e;
}

void AddBox(b2BodyId body, Vec2 halfSize, Vec2 center, f32 friction, bool isSensor) {
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.material.friction = friction;
    sd.isSensor = isSensor;
    const b2Polygon box = b2MakeOffsetBox(halfSize.x, halfSize.y, physics::ToB2(center), b2Rot_identity);
    b2CreatePolygonShape(body, &sd, &box);
}

void AddCircle(b2BodyId body, f32 radius, Vec2 center, f32 friction) {
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.material.friction = friction;
    const b2Circle circle{physics::ToB2(center), radius};
    b2CreateCircleShape(body, &sd, &circle);
}

} // namespace nuts_bolts::game
