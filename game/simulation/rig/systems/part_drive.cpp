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

constexpr f32 kEmptyBalloonLift = 0.4f; // lift left in a balloon that has vented all its air
constexpr f32 kHonkFlash = 0.2f;        // seconds a horn stays lit after a blast

f32 scaled(f32 perKg, f32 max, f32 mass, f32 motorMultiplier) {
    return std::min(perKg * mass, max) * motorMultiplier;
}

struct DriveInput {
    f32 drive; // summed bindings of held keys, clamped to [-1, 1]
    bool any;
    bool rising;
};

DriveInput readDrive(const PartNode& node, const PlayerInput& in) {
    DriveInput d{0.0f, false, false};
    for (u32 k = 0; k < kActionButtonCount; ++k) {
        if (node.bind[k] == 0 || !held(in.now, actionButton(static_cast<int>(k)))) {
            continue;
        }
        d.drive += static_cast<f32>(node.bind[k]);
        d.any = true;
        d.rising = d.rising || !held(in.prev, actionButton(static_cast<int>(k)));
    }
    d.drive = std::clamp(d.drive, -1.0f, 1.0f);
    return d;
}

// Whether the rig's core still goes slower than thrustTopSpeed x maxMoveSpeed along dir, so a
// thruster or balloon pushing that way may add force.
bool underTopSpeed(ecs::World& w, ecs::Entity core, b2Vec2 dir, const CoreTuning& c) {
    const b2Vec2 v = b2Body_GetLinearVelocity(w.get<RigidBody>(core)->id);
    return v.x * dir.x + v.y * dir.y < c.thrustTopSpeed * c.maxMoveSpeed;
}

void drivePunch(ecs::World& w, ecs::Entity e, RigPart& p, const RigidBody& rb, const PartStats& s,
                const DriveInput& d, f32 mass, f32 dt, f32 multiplier) {
    Punch& punch = *w.get<Punch>(e);
    punch.timer -= dt;
    // A new punch once the last one has had as long to come back as it had to go out.
    if (d.rising && punch.timer <= -s.punchTime) {
        punch.timer = s.punchTime;
        punch.landed = 0;
        pushRigEvent(w, GameEventType::Piston, w.get<Rig>(p.owner)->player, w.get<Pose>(e)->position,
                     static_cast<u8>(p.type));
    }
    const PartJoint& j = *w.get<PartJoint>(e);
    const bool out = punch.timer > 0.0f;
    p.active = out ? 1 : 0;
    b2PrismaticJoint_SetTargetMotorSpeed(j.id, out ? s.extendSpeed : -s.retractSpeed);
    b2PrismaticJoint_SetMaxMotorForce(
        j.id, scaled(out ? s.forcePerKg : s.retractForcePerKg, s.forceMax, mass, multiplier));
    if (!out || punch.landed != 0) {
        return;
    }
    // Big knockback, little damage: the first rig the glove touches is shoved along the punch.
    const b2Vec2 dir = b2Body_GetWorldVector(rb.id, b2Vec2{1.0f, 0.0f});
    forEachTouching(rb.id, [&](b2ShapeId other, Vec2, const b2Manifold&) {
        if (punch.landed != 0) {
            return;
        }
        const ecs::Entity oe = physics::entityOf(other);
        const RigPart* op = w.alive(oe) ? w.get<RigPart>(oe) : nullptr;
        if (op == nullptr || op->owner == p.owner) {
            return;
        }
        const Rig* target = w.get<Rig>(op->owner);
        if (target == nullptr) {
            return;
        }
        const f32 impulse = s.knockback * target->totalMass;
        b2Body_ApplyLinearImpulseToCenter(w.get<RigidBody>(op->owner)->id,
                                          b2Vec2{dir.x * impulse, dir.y * impulse + impulse * kPunchLift},
                                          true);
        punch.landed = 1;
    });
}

void driveBalloon(ecs::World& w, Thruster& air, RigPart& p, const RigidBody& rb, const PartStats& s,
                  const DriveInput& d, f32 mass, f32 dt, const Tuning& t) {
    const f32 multiplier = t.motorMultiplier;
    if (air.locked != 0 && air.fuel >= s.lockoutFuel) {
        air.locked = 0;
    }
    const bool venting = d.any && air.locked == 0 && air.fuel > 0.0f;
    p.active = venting ? 1 : 0;
    if (venting) {
        air.fuel -= dt;
        if (air.fuel <= 0.0f) {
            air.fuel = 0.0f;
            air.locked = 1;
        }
        // Air rushes out of the knot, so the balloon pulls the rig the way it points.
        const b2Vec2 dir = b2Body_GetWorldVector(rb.id, b2Vec2{1.0f, 0.0f});
        if (underTopSpeed(w, p.owner, dir, t.core)) {
            const f32 thrust = scaled(s.accel, s.thrustMax, mass, multiplier);
            b2Body_ApplyForceToCenter(rb.id, b2Vec2{dir.x * thrust, dir.y * thrust}, true);
        }
    } else {
        air.fuel = std::min(s.fuel, air.fuel + s.regen * dt);
    }
    const f32 full = s.fuel > 0.0f ? air.fuel / s.fuel : 1.0f;
    const f32 lift = s.lift * mass * (kEmptyBalloonLift + (1.0f - kEmptyBalloonLift) * full);
    b2Body_ApplyForceToCenter(rb.id, b2Vec2{0.0f, lift}, true);
}

} // namespace

void partDriveSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = activeTuning(w);
    w.query<RigPart, PartJoint, RigidBody>().each([&](ecs::Entity e, RigPart& p, const PartJoint& j,
                                                      const RigidBody& rb) {
        const Rig* rig = w.get<Rig>(p.owner);
        if (rig == nullptr) {
            return; // debris parts are not driven
        }
        const PartNode& node = w.get<RigDesign>(p.owner)->blueprint.nodes[static_cast<u32>(p.node)];
        const DriveInput d = readDrive(node, *w.get<PlayerInput>(p.owner));
        const PartStats& s = partStats(t, p.type);
        const f32 mass = rig->totalMass;
        p.active = d.any ? 1 : 0;
        switch (partGeometry(p.type).drive) {
        case DriveKind::Servo: {
            const f32 target = d.drive * s.swing;
            const f32 angle = b2RevoluteJoint_GetCurrentAngle(j.id);
            b2RevoluteJoint_SetTargetMotorSpeed(j.id,
                                                std::clamp(s.gain * (target - angle), -s.speed, s.speed));
            b2RevoluteJoint_SetMaxMotorTorque(j.id,
                                              scaled(s.torquePerKg, s.torqueMax, mass, t.motorMultiplier) *
                                                  (d.any ? 1.0f : s.holdRatio));
            break;
        }
        case DriveKind::Spin: {
            const f32 torque = scaled(s.torquePerKg, s.torqueMax, mass, t.motorMultiplier);
            b2RevoluteJoint_SetTargetMotorSpeed(j.id, -d.drive * s.speed);
            b2RevoluteJoint_SetMaxMotorTorque(j.id, d.any ? torque : torque * s.idleRatio);
            break;
        }
        case DriveKind::Piston:
            if (d.any) {
                b2PrismaticJoint_SetTargetMotorSpeed(j.id, s.extendSpeed);
                b2PrismaticJoint_SetMaxMotorForce(j.id,
                                                  scaled(s.forcePerKg, s.forceMax, mass, t.motorMultiplier));
            } else {
                b2PrismaticJoint_SetTargetMotorSpeed(j.id, -s.retractSpeed);
                b2PrismaticJoint_SetMaxMotorForce(
                    j.id, scaled(s.retractForcePerKg, s.forceMax, mass, t.motorMultiplier));
            }
            if (d.rising) {
                pushRigEvent(w, GameEventType::Piston, rig->player, w.get<Pose>(e)->position,
                             static_cast<u8>(p.type));
            }
            break;
        case DriveKind::Thrust: {
            Thruster& th = *w.get<Thruster>(e);
            if (th.locked != 0 && th.fuel >= s.lockoutFuel) {
                th.locked = 0;
            }
            const bool firing = d.any && th.locked == 0 && th.fuel > 0.0f;
            p.active = firing ? 1 : 0;
            if (!firing) {
                th.fuel = std::min(s.fuel, th.fuel + s.regen * ctx.dt);
                break;
            }
            th.fuel -= ctx.dt;
            if (th.fuel <= 0.0f) {
                th.fuel = 0.0f;
                th.locked = 1;
            }
            const b2Vec2 back = b2Body_GetWorldVector(rb.id, b2Vec2{-1.0f, 0.0f});
            if (underTopSpeed(w, p.owner, back, t.core)) {
                const f32 thrust = scaled(s.accel, s.thrustMax, mass, t.motorMultiplier);
                b2Body_ApplyForceToCenter(rb.id, b2Vec2{back.x * thrust, back.y * thrust}, true);
            }
            break;
        }
        case DriveKind::Grab: {
            Grip& g = *w.get<Grip>(e);
            if (d.rising) {
                g.closed = g.closed != 0 ? 0 : 1;
                if (g.closed == 0) {
                    releaseGrip(g);
                }
            }
            p.active = g.closed;
            break;
        }
        case DriveKind::Punch:
            drivePunch(w, e, p, rb, s, d, mass, ctx.dt, t.motorMultiplier);
            break;
        case DriveKind::Buoyant:
            driveBalloon(w, *w.get<Thruster>(e), p, rb, s, d, mass, ctx.dt, t);
            break;
        case DriveKind::Honk: {
            Horn& horn = *w.get<Horn>(e);
            horn.cooldown = std::max(0.0f, horn.cooldown - ctx.dt);
            if (d.rising && horn.cooldown <= 0.0f) {
                horn.cooldown = s.honkCooldown;
                horn.fired = 1; // hornBlastSystem pushes the others away and clears it
                pushRigEvent(w, GameEventType::Piston, rig->player, w.get<Pose>(e)->position,
                             static_cast<u8>(p.type));
            }
            p.active = horn.cooldown > s.honkCooldown - kHonkFlash ? 1 : 0;
            break;
        }
        case DriveKind::Magnet:
            w.get<Magnet>(e)->on = d.any ? 1 : 0;
            break;
        case DriveKind::Suction: {
            Suction& cup = *w.get<Suction>(e);
            cup.want = d.any ? 1 : 0;
            p.active = B2_IS_NON_NULL(cup.joint) ? 1 : 0;
            break;
        }
        case DriveKind::None:
            break;
        }
    });
}

} // namespace nuts_bolts::game
