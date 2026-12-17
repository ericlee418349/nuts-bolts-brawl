#include "rig/rig_systems.hpp"

#include <algorithm>
#include <cmath>

#include "ecs/world.hpp"
#include "input/player_input.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using input::PlayerInput;
using physics::Pose;
using physics::RigidBody;

constexpr f32 kMoveDeadZone = 0.25f;

f32 wrapAngle(f32 a) {
    constexpr f32 kPi = 3.14159265358979f;
    a = std::fmod(a + kPi, 2.0f * kPi);
    return (a < 0.0f ? a + 2.0f * kPi : a) - kPi;
}

f32 computeRigCenterOfMass(ecs::World& w, ecs::Entity rig, Vec2& com) {
    f32 mass = 0.0f;
    Vec2 sum{};
    w.query<RigPart, RigidBody>().each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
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
void jumpRig(ecs::World& w, ecs::Entity rig, const Pose& corePose, const CoreTuning& c) {
    const f32 tilt = wrapAngle(corePose.angle);
    const f32 spin =
        std::fabs(tilt) > c.selfRightAngle ? (tilt > 0.0f ? -c.selfRightSpeed : c.selfRightSpeed) : 0.0f;
    Vec2 com{};
    computeRigCenterOfMass(w, rig, com);
    w.query<RigPart, RigidBody>().each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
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

void moveRigSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = getActiveTuning(w);
    const CoreTuning& c = t.core;
    w.query<Rig, PlayerInput, RigidBody, Pose>().each([&](ecs::Entity e, Rig& rig, const PlayerInput& in,
                                                          const RigidBody& rb, const Pose& pose) {
        rig.jumpCooldown -= ctx.dt;
        rig.breakCooldown -= ctx.dt;
        if (rig.needsRespawn != 0) {
            return;
        }
        const f32 axis = axisToFloat(in.current.moveX);
        if (std::fabs(axis) > kMoveDeadZone) {
            const f32 dir = axis > 0.0f ? 1.0f : -1.0f;
            const f32 maxSpeed = c.maxMoveSpeed * std::min(1.0f, std::sqrt(c.speedMassRef / rig.totalMass));
            if (b2Body_GetLinearVelocity(rb.id).x * dir < maxSpeed) {
                const f32 accel = c.moveAccel * (rig.isGrounded != 0 ? 1.0f : c.airAccelRatio);
                b2Body_ApplyForceToCenter(rb.id, b2Vec2{dir * accel * rig.totalMass, 0.0f}, true);
            }
        }
        if (isHeld(in.current, kButtonJump) && rig.jumpCooldown <= 0.0f && rig.isGrounded != 0) {
            rig.jumpCooldown = c.jumpCooldown;
            jumpRig(w, e, pose, c);
            pushRigEvent(w, GameEventType::Jump, rig.player, pose.position);
        }
    });
}

} // namespace nuts_bolts::game
