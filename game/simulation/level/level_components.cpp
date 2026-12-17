#include "level/level_components.hpp"

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"

namespace nuts_bolts::game {

void RegisterLevelComponents(ecs::World& w) {
    w.RegisterComponent<Terrain>("Terrain");
    w.RegisterComponent<StaticBox>("StaticBox");
}

ecs::Entity SpawnStaticBox(ecs::World& w, const StaticBoxDef& def) {
    const ecs::Entity e = w.Spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.position = physics::ToB2(def.center);
    bd.rotation = b2MakeRot(def.angle);
    bd.userData = physics::ToUserData(e);
    const b2BodyId body = b2CreateBody(ecs::GetSingleton<physics::PhysicsWorld>(w).id, &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.material.friction = def.friction;
    sd.material.tangentSpeed = def.tangentSpeed;
    const b2Polygon box = b2MakeBox(def.halfSize.x, def.halfSize.y);
    b2CreatePolygonShape(body, &sd, &box);
    w.Add<physics::RigidBody>(e, physics::RigidBody{body});
    w.Add<physics::Pose>(e, physics::ReadPose(body));
    w.Add<Terrain>(e);
    w.Add<StaticBox>(e, StaticBox{def.halfSize, def.angle});
    return e;
}

} // namespace nuts_bolts::game
