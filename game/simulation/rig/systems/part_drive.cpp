#include "rig/rig_systems.hpp"

#include <algorithm>

#include "ecs/world.hpp"
#include "input/player_input.hpp"
#include "parts/part_catalog.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using input::PlayerInput;
using physics::Pose;
using physics::RigidBody;

constexpr f32 EMPTY_BALLOON_LIFT = 0.4f; // lift left in a balloon that has vented all its air
constexpr f32 HONK_FLASH = 0.2f;         // seconds a horn stays lit after a blast

f32 ComputeScaledForce(f32 perKg, f32 max, f32 mass, f32 motorMultiplier) {
    return std::min(perKg * mass, max) * motorMultiplier;
}

struct DriveInput {
    f32 drive; // summed bindings of held keys, clamped to [-1, 1]
    bool hasInput;
    bool isRising;
};

DriveInput ReadDrive(const PartNode& node, const PlayerInput& in) {
    DriveInput d{0.0f, false, false};
    for (u32 k = 0; k < ACTION_BUTTON_COUNT; ++k) {
        if (node.bind[k] == 0 || !IsHeld(in.current, GetActionButton(static_cast<int>(k)))) {
            continue;
        }
        d.drive += static_cast<f32>(node.bind[k]);
        d.hasInput = true;
        d.isRising = d.isRising || !IsHeld(in.previous, GetActionButton(static_cast<int>(k)));
    }
    d.drive = std::clamp(d.drive, -1.0f, 1.0f);
    return d;
}

// Whether the rig's core still goes slower than thrustTopSpeed x maxMoveSpeed along dir, so a
// thruster or balloon pushing that way may add force.
bool IsUnderTopSpeed(ecs::World& w, ecs::Entity core, b2Vec2 dir, const CoreTuning& c) {
    const b2Vec2 v = b2Body_GetLinearVelocity(w.Get<RigidBody>(core)->id);
    return v.x * dir.x + v.y * dir.y < c.thrustTopSpeed * c.maxMoveSpeed;
}

void DrivePunch(ecs::World& w, ecs::Entity e, RigPart& p, const RigidBody& rb, const PartStats& s,
                const DriveInput& d, f32 mass, f32 dt, f32 multiplier) {
    Punch& punch = *w.Get<Punch>(e);
    punch.timer -= dt;
    // A new punch once the last one has had as long to come back as it had to go out.
    if (d.isRising && punch.timer <= -s.punchTime) {
        punch.timer = s.punchTime;
        punch.hasLanded = 0;
        PushRigEvent(w, GameEventType::Piston, w.Get<Rig>(p.owner)->player, w.Get<Pose>(e)->position,
                     static_cast<u8>(p.type));
    }
    const PartJoint& j = *w.Get<PartJoint>(e);
    const bool isOut = punch.timer > 0.0f;
    p.isActive = isOut ? 1 : 0;
    b2PrismaticJoint_SetTargetMotorSpeed(j.id, isOut ? s.extendSpeed : -s.retractSpeed);
    b2PrismaticJoint_SetMaxMotorForce(
        j.id, ComputeScaledForce(isOut ? s.forcePerKg : s.retractForcePerKg, s.forceMax, mass, multiplier));
    if (!isOut || punch.hasLanded != 0) {
        return;
    }
    // Big knockback, little damage: the first rig the glove touches is shoved along the punch.
    const b2Vec2 dir = b2Body_GetWorldVector(rb.id, b2Vec2{1.0f, 0.0f});
    ForEachTouching(rb.id, [&](b2ShapeId other, Vec2, const b2Manifold&) {
        if (punch.hasLanded != 0) {
            return;
        }
        const ecs::Entity oe = physics::GetBodyEntity(other);
        const RigPart* op = w.IsAlive(oe) ? w.Get<RigPart>(oe) : nullptr;
        if (op == nullptr || op->owner == p.owner) {
            return;
        }
        const Rig* target = w.Get<Rig>(op->owner);
        if (target == nullptr) {
            return;
        }
        const f32 impulse = s.knockback * target->totalMass;
        b2Body_ApplyLinearImpulseToCenter(w.Get<RigidBody>(op->owner)->id,
                                          b2Vec2{dir.x * impulse, dir.y * impulse + impulse * PUNCH_LIFT},
                                          true);
        punch.hasLanded = 1;
    });
}

void DriveBalloon(ecs::World& w, Thruster& air, RigPart& p, const RigidBody& rb, const PartStats& s,
                  const DriveInput& d, f32 mass, f32 dt, const Tuning& t) {
    const f32 multiplier = t.motorMultiplier;
    if (air.isLocked != 0 && air.fuel >= s.lockoutFuel) {
        air.isLocked = 0;
    }
    const bool isVenting = d.hasInput && air.isLocked == 0 && air.fuel > 0.0f;
    p.isActive = isVenting ? 1 : 0;
    if (isVenting) {
        air.fuel -= dt;
        if (air.fuel <= 0.0f) {
            air.fuel = 0.0f;
            air.isLocked = 1;
        }
        // Air rushes out of the knot, so the balloon pulls the rig the way it points.
        const b2Vec2 dir = b2Body_GetWorldVector(rb.id, b2Vec2{1.0f, 0.0f});
        if (IsUnderTopSpeed(w, p.owner, dir, t.core)) {
            const f32 thrust = ComputeScaledForce(s.accel, s.thrustMax, mass, multiplier);
            b2Body_ApplyForceToCenter(rb.id, b2Vec2{dir.x * thrust, dir.y * thrust}, true);
        }
    } else {
        air.fuel = std::min(s.fuel, air.fuel + s.regen * dt);
    }
    const f32 full = s.fuel > 0.0f ? air.fuel / s.fuel : 1.0f;
    const f32 lift = s.lift * mass * (EMPTY_BALLOON_LIFT + (1.0f - EMPTY_BALLOON_LIFT) * full);
    b2Body_ApplyForceToCenter(rb.id, b2Vec2{0.0f, lift}, true);
}

} // namespace

void DrivePartSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = GetActiveTuning(w);
    w.Query<RigPart, PartJoint, RigidBody>().Each(
        [&](ecs::Entity e, RigPart& p, const PartJoint& j, const RigidBody& rb) {
            const Rig* rig = w.Get<Rig>(p.owner);
            if (rig == nullptr) {
                return; // debris parts are not driven
            }
            const PartNode& node = w.Get<RigDesign>(p.owner)->blueprint.nodes[static_cast<u32>(p.node)];
            const DriveInput d = ReadDrive(node, *w.Get<PlayerInput>(p.owner));
            const PartStats& s = GetPartStats(t, p.type);
            const f32 mass = rig->totalMass;
            p.isActive = d.hasInput ? 1 : 0;
            switch (GetPartGeometry(p.type).drive) {
            case DriveType::Servo: {
                const f32 target = d.drive * s.swing;
                const f32 angle = b2RevoluteJoint_GetCurrentAngle(j.id);
                b2RevoluteJoint_SetTargetMotorSpeed(j.id,
                                                    std::clamp(s.gain * (target - angle), -s.speed, s.speed));
                b2RevoluteJoint_SetMaxMotorTorque(
                    j.id, ComputeScaledForce(s.torquePerKg, s.torqueMax, mass, t.motorMultiplier) *
                              (d.hasInput ? 1.0f : s.holdRatio));
                break;
            }
            case DriveType::Spin: {
                const f32 torque = ComputeScaledForce(s.torquePerKg, s.torqueMax, mass, t.motorMultiplier);
                b2RevoluteJoint_SetTargetMotorSpeed(j.id, -d.drive * s.speed);
                b2RevoluteJoint_SetMaxMotorTorque(j.id, d.hasInput ? torque : torque * s.idleRatio);
                break;
            }
            case DriveType::Piston:
                if (d.hasInput) {
                    b2PrismaticJoint_SetTargetMotorSpeed(j.id, s.extendSpeed);
                    b2PrismaticJoint_SetMaxMotorForce(
                        j.id, ComputeScaledForce(s.forcePerKg, s.forceMax, mass, t.motorMultiplier));
                } else {
                    b2PrismaticJoint_SetTargetMotorSpeed(j.id, -s.retractSpeed);
                    b2PrismaticJoint_SetMaxMotorForce(
                        j.id, ComputeScaledForce(s.retractForcePerKg, s.forceMax, mass, t.motorMultiplier));
                }
                if (d.isRising) {
                    PushRigEvent(w, GameEventType::Piston, rig->player, w.Get<Pose>(e)->position,
                                 static_cast<u8>(p.type));
                }
                break;
            case DriveType::Thrust: {
                Thruster& th = *w.Get<Thruster>(e);
                if (th.isLocked != 0 && th.fuel >= s.lockoutFuel) {
                    th.isLocked = 0;
                }
                const bool isFiring = d.hasInput && th.isLocked == 0 && th.fuel > 0.0f;
                p.isActive = isFiring ? 1 : 0;
                if (!isFiring) {
                    th.fuel = std::min(s.fuel, th.fuel + s.regen * ctx.dt);
                    break;
                }
                th.fuel -= ctx.dt;
                if (th.fuel <= 0.0f) {
                    th.fuel = 0.0f;
                    th.isLocked = 1;
                }
                const b2Vec2 back = b2Body_GetWorldVector(rb.id, b2Vec2{-1.0f, 0.0f});
                if (IsUnderTopSpeed(w, p.owner, back, t.core)) {
                    const f32 thrust = ComputeScaledForce(s.accel, s.thrustMax, mass, t.motorMultiplier);
                    b2Body_ApplyForceToCenter(rb.id, b2Vec2{back.x * thrust, back.y * thrust}, true);
                }
                break;
            }
            case DriveType::Grab: {
                Grip& g = *w.Get<Grip>(e);
                if (d.isRising) {
                    g.isClosed = g.isClosed != 0 ? 0 : 1;
                    if (g.isClosed == 0) {
                        ReleaseGrip(g);
                    }
                }
                p.isActive = g.isClosed;
                break;
            }
            case DriveType::Punch:
                DrivePunch(w, e, p, rb, s, d, mass, ctx.dt, t.motorMultiplier);
                break;
            case DriveType::Buoyant:
                DriveBalloon(w, *w.Get<Thruster>(e), p, rb, s, d, mass, ctx.dt, t);
                break;
            case DriveType::Honk: {
                Horn& horn = *w.Get<Horn>(e);
                horn.cooldown = std::max(0.0f, horn.cooldown - ctx.dt);
                if (d.isRising && horn.cooldown <= 0.0f) {
                    horn.cooldown = s.honkCooldown;
                    horn.hasFired = 1; // ApplyHornBlastSystem pushes the others away and clears it
                    PushRigEvent(w, GameEventType::Piston, rig->player, w.Get<Pose>(e)->position,
                                 static_cast<u8>(p.type));
                }
                p.isActive = horn.cooldown > s.honkCooldown - HONK_FLASH ? 1 : 0;
                break;
            }
            case DriveType::Magnet:
                w.Get<Magnet>(e)->isPulling = d.hasInput ? 1 : 0;
                break;
            case DriveType::Suction: {
                Suction& cup = *w.Get<Suction>(e);
                cup.wantsStick = d.hasInput ? 1 : 0;
                p.isActive = B2_IS_NON_NULL(cup.joint) ? 1 : 0;
                break;
            }
            case DriveType::None:
                break;
            }
        });
}

} // namespace nuts_bolts::game
