#include "level/level_components.hpp"

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"

namespace nuts_bolts::game {

void registerLevelComponents(ecs::World& w) {
    w.registerComponent<Terrain>("Terrain");
    w.registerComponent<StaticBox>("StaticBox");
}

ecs::Entity spawnStaticBox(ecs::World& w, const StaticBoxDef& def) {
    const ecs::Entity e = w.spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.position = physics::toB2(def.center);
    bd.rotation = b2MakeRot(def.angle);
    bd.userData = physics::toUserData(e);
    const b2BodyId body = b2CreateBody(ecs::getSingleton<physics::PhysicsWorld>(w).id, &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.material.friction = def.friction;
    sd.material.tangentSpeed = def.tangentSpeed;
    const b2Polygon box = b2MakeBox(def.halfSize.x, def.halfSize.y);
    b2CreatePolygonShape(body, &sd, &box);
    w.add<physics::RigidBody>(e, physics::RigidBody{body});
    w.add<physics::Pose>(e, physics::readPose(body));
    w.add<Terrain>(e);
    w.add<StaticBox>(e, StaticBox{def.halfSize, def.angle});
    return e;
}

} // namespace nuts_bolts::game
