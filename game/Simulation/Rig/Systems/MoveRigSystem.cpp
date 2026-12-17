#include "Rig/RigSystems.hpp"

#include <algorithm>
#include <cmath>

#include "Ecs/EventWorld.hpp"
#include "Ecs/World.hpp"
#include "Input/PlayerInput.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigComponents.hpp"
#include "Rig/RigEvents.hpp"
#include "Rig/RigUtil.hpp"

namespace nuts_bolts::game {

namespace {

using input::PlayerInput;
using physics::Pose;
using physics::RigidBody;

constexpr f32 MOVE_DEAD_ZONE = 0.25f;

f32 WrapAngle(f32 a) {
    constexpr f32 PI = 3.14159265358979f;
    a = std::fmod(a + PI, 2.0f * PI);
    return (a < 0.0f ? a + 2.0f * PI : a) - PI;
}

f32 ComputeRigCenterOfMass(ecs::World& w, ecs::Entity rig, Vec2& com) {
    f32 mass = 0.0f;
    Vec2 sum{};
    w.Query<RigPart, RigidBody>().Each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        if (p.owner == rig) {
            const f32 m = b2Body_GetMass(rb.id);
            const b2Vec2 c = b2Body_GetWorldCenter(rb.id);
            sum += Vec2{c.x, c.y} * m;
            mass += m;
        }
    });
    com = mass > 0.0f ? sum * (1.0f / mass) : Vec2{};
    return mass;
}

// Guaranteed jump: the whole rig gets at least jumpSpeed upwards; a badly tilted rig also
// gets a rigid-body spin back towards upright (spec 1.7).
void JumpRig(ecs::World& w, ecs::Entity rig, const Pose& corePose, const CoreTuning& c) {
    const f32 tilt = WrapAngle(corePose.angle);
    const f32 spin =
        std::fabs(tilt) > c.selfRightAngle ? (tilt > 0.0f ? -c.selfRightSpeed : c.selfRightSpeed) : 0.0f;
    Vec2 com{};
    ComputeRigCenterOfMass(w, rig, com);
    w.Query<RigPart, RigidBody>().Each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        if (p.owner != rig) {
            return;
        }
        const b2Vec2 v = b2Body_GetLinearVelocity(rb.id);
        const b2Vec2 at = b2Body_GetWorldCenter(rb.id);
        b2Body_SetLinearVelocity(
            rb.id, b2Vec2{v.x - spin * (at.y - com.y), std::max(v.y, c.jumpSpeed) + spin * (at.x - com.x)});
        b2Body_SetAngularVelocity(rb.id, b2Body_GetAngularVelocity(rb.id) + spin);
    });
}

} // namespace

void MoveRigSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = GetActiveTuning(w);
    const CoreTuning& c = t.core;
    w.Query<Rig, PlayerInput, RigidBody, Pose>().Each([&](ecs::Entity e, Rig& rig, const PlayerInput& in,
                                                          const RigidBody& rb, const Pose& pose) {
        rig.jumpCooldown -= ctx.dt;
        rig.breakCooldown -= ctx.dt;
        if (rig.needsRespawn != 0) {
            return;
        }
        const f32 axis = AxisToFloat(in.current.moveX);
        if (std::fabs(axis) > MOVE_DEAD_ZONE) {
            const f32 dir = axis > 0.0f ? 1.0f : -1.0f;
            const f32 maxSpeed = c.maxMoveSpeed * std::min(1.0f, std::sqrt(c.speedMassRef / rig.totalMass));
            if (b2Body_GetLinearVelocity(rb.id).x * dir < maxSpeed) {
                const f32 accel = c.moveAccel * (rig.isGrounded != 0 ? 1.0f : c.airAccelRatio);
                b2Body_ApplyForceToCenter(rb.id, b2Vec2{dir * accel * rig.totalMass, 0.0f}, true);
            }
        }
        if (IsHeld(in.current, ButtonJump) && rig.jumpCooldown <= 0.0f && rig.isGrounded != 0) {
            rig.jumpCooldown = c.jumpCooldown;
            JumpRig(w, e, pose, c);
            ecs::SendEvent(w, JumpEvent{rig.player, pose.position});
        }
    });
}

} // namespace nuts_bolts::game
