#include "rig/rig_util.hpp"

#include <array>
#include <cmath>

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"
#include "rig/game_events.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

const Tuning& getActiveTuning(ecs::World& w) {
    return ecs::getSingleton<ActiveTuning>(w).value;
}

void pushRigEvent(ecs::World& w, GameEventType type, u8 player, Vec2 at, u8 part) {
    pushGameEvent(w, GameEvent{type, player, at, kNoPlayer, part});
}

b2JointId createWeldAt(b2WorldId world, b2BodyId a, b2BodyId b, Vec2 at) {
    const b2Vec2 point = physics::toB2(at);
    b2WeldJointDef def = b2DefaultWeldJointDef();
    def.base.bodyIdA = a;
    def.base.bodyIdB = b;
    const b2WorldTransform xa = b2Body_GetTransform(a);
    const b2WorldTransform xb = b2Body_GetTransform(b);
    def.base.localFrameA = b2Transform{b2Body_GetLocalPoint(a, point), b2Rot_identity};
    def.base.localFrameB = b2Transform{b2Body_GetLocalPoint(b, point), b2InvMulRot(xb.q, xa.q)};
    return b2CreateWeldJoint(world, &def);
}

bool isTornLoose(b2JointId joint, f32 rigMass, f32 limitDv, f32 dt) {
    const b2Vec2 f = b2Joint_GetConstraintForce(joint);
    return std::sqrt(f.x * f.x + f.y * f.y) * dt / rigMass > limitDv;
}

void releaseGrip(Grip& g) {
    if (b2Joint_IsValid(g.joint)) {
        b2DestroyJoint(g.joint);
    }
    g.joint = b2_nullJointId;
}

void setGroup(b2BodyId body, i32 group) {
    std::array<b2ShapeId, 8> shapes{};
    const int n = b2Body_GetShapes(body, shapes.data(), static_cast<int>(shapes.size()));
    for (int i = 0; i < n; ++i) {
        b2Filter f = b2Shape_GetFilter(shapes[static_cast<u32>(i)]);
        f.groupIndex = group;
        b2Shape_SetFilter(shapes[static_cast<u32>(i)], f);
    }
}

} // namespace nuts_bolts::game
