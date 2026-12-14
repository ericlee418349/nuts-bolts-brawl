#include "rig/rig_systems.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/assert.hpp"
#include "core/fixed_vector.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "input/player_input.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_spawn.hpp"

namespace nuts_bolts::game {

void pushGameEvent(ecs::World& w, const GameEvent& e) {
    GameEvents& ev = ecs::singleton<GameEvents>(w);
    if (ev.events.size() < ev.events.capacity()) {
        ev.events.push_back(e);
    }
}

void reportHit(ecs::World& w, const Rig& victim, u8 attacker, u8 part, Vec2 at, u64 tick) {
    if (victim.lastHitBy == attacker && tick - victim.lastHitTick < kHitRepeatTicks) {
        return;
    }
    GameEvents& ev = ecs::singleton<GameEvents>(w);
    if (ev.events.size() * 2 >= ev.events.capacity()) {
        return;
    }
    ev.events.push_back(GameEvent{GameEventType::Hit, victim.player, at, attacker, part});
}

namespace {

// What a rig body hit with, as a GameEvent part: its PartType, or kBodyPart for the core.
u8 hitPart(const RigPart& p) {
    return p.node == kCoreParent ? kBodyPart : static_cast<u8>(p.type);
}

using input::PlayerInput;
using physics::Pose;
using physics::RigidBody;

constexpr int kContactCapacity = 16;
constexpr f32 kMoveDeadZone = 0.25f;
constexpr i32 kDebrisGroupBase = 100;
constexpr i32 kDebrisGroupSpan = 20000;
constexpr u32 kMaxRigs = 8;
constexpr f32 kPunchLift = 0.35f;       // share of a punch's knockback that also lifts the target
constexpr f32 kEmptyBalloonLift = 0.4f; // lift left in a balloon that has vented all its air
constexpr f32 kHonkFlash = 0.2f;        // seconds a horn stays lit after a blast
constexpr f32 kHonkFalloff = 0.5f;      // share of a blast's knockback lost at the edge of its reach
constexpr f32 kHonkMinDistance = 0.05f; // closer than this, a blast pushes straight up
constexpr u32 kMaxMagnets = 16;         // magnets pulling at once (more are left idle)
constexpr f32 kMagnetFalloff = 0.5f;    // share of the pull lost at the edge of its reach
constexpr f32 kMagnetMinDistance = 0.1f;
constexpr f32 kMagnetLooseBoost = 1.5f; // loose pieces are pulled this much harder than rigs
constexpr u32 kMaxTapedPieces = 32;     // pieces stuck to tape rolls across the arena

const Tuning& tuningOf(ecs::World& w) {
    return ecs::singleton<ActiveTuning>(w).value;
}

f32 scaled(f32 perKg, f32 max, f32 mass, f32 motorMultiplier) {
    return std::min(perKg * mass, max) * motorMultiplier;
}

void pushEvent(ecs::World& w, GameEventType type, u8 player, Vec2 at, u8 part = kNoPart) {
    pushGameEvent(w, GameEvent{type, player, at, kNoPlayer, part});
}

// Calls fn(otherShape, contactPoint, manifold) for every touching contact of body.
template <class Fn>
void forEachTouching(b2BodyId body, Fn&& fn) {
    // Filled by Box2D up to n; zeroing the whole array every call would be wasted work.
    std::array<b2ContactData, kContactCapacity> contacts; // NOLINT(cppcoreguidelines-pro-type-member-init)
    const int n = b2Body_GetContactData(body, contacts.data(), kContactCapacity);
    for (int i = 0; i < n; ++i) {
        const b2ContactData& c = contacts[static_cast<u32>(i)];
        if (c.manifold.pointCount == 0) {
            continue;
        }
        const b2BodyId bodyA = b2Shape_GetBody(c.shapeIdA);
        const bool aIsMine = B2_ID_EQUALS(bodyA, body);
        // Manifold anchors are relative to body A's centre of mass.
        const b2Vec2 centreA = b2Body_GetWorldCenter(bodyA);
        const b2Vec2 anchor = c.manifold.points[0].anchorA;
        fn(aIsMine ? c.shapeIdB : c.shapeIdA, Vec2{centreA.x + anchor.x, centreA.y + anchor.y}, c.manifold);
    }
}

f32 wrapAngle(f32 a) {
    constexpr f32 kPi = 3.14159265358979f;
    a = std::fmod(a + kPi, 2.0f * kPi);
    return (a < 0.0f ? a + 2.0f * kPi : a) - kPi;
}

f32 rigCenterOfMass(ecs::World& w, ecs::Entity rig, Vec2& com) {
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
void jump(ecs::World& w, ecs::Entity rig, const Pose& corePose, const CoreTuning& c) {
    const f32 tilt = wrapAngle(corePose.angle);
    const f32 spin =
        std::fabs(tilt) > c.selfRightAngle ? (tilt > 0.0f ? -c.selfRightSpeed : c.selfRightSpeed) : 0.0f;
    Vec2 com{};
    rigCenterOfMass(w, rig, com);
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

// Welds body b to body a where they touch, keeping their current poses.
b2JointId weldAt(b2WorldId world, b2BodyId a, b2BodyId b, Vec2 at) {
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

// Pulled hard enough on this step (as a change of the rig's speed) to tear loose.
bool tornLoose(b2JointId joint, f32 rigMass, f32 limitDv, f32 dt) {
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

void setAssemblyGroup(ecs::World& w, ecs::Entity owner, i32 group) {
    w.query<RigPart, RigidBody>().each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        if (p.owner == owner) {
            setGroup(rb.id, group);
        }
    });
}

void disableMotor(b2JointId joint) {
    if (!b2Joint_IsValid(joint)) {
        return;
    }
    switch (b2Joint_GetType(joint)) {
    case b2_revoluteJoint:
        b2RevoluteJoint_EnableMotor(joint, false);
        break;
    case b2_prismaticJoint:
        b2PrismaticJoint_EnableMotor(joint, false);
        break;
    default:
        break;
    }
}

bool finite(Vec2 v) {
    return std::isfinite(v.x) && std::isfinite(v.y);
}

} // namespace

void beginTickSystem(ecs::World& w, const ecs::TickContext& ctx) {
    ecs::singleton<GameEvents>(w).events.clear();
    ecs::singleton<ArenaState>(w).tick = ctx.tick;
}

void rigGroundSystem(ecs::World& w, const ecs::TickContext&) {
    w.query<Rig>().each([](ecs::Entity, Rig& r) { r.grounded = 0; });
    w.query<RigPart, RigidBody>().each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        Rig* rig = w.get<Rig>(p.owner);
        if (rig == nullptr || rig->grounded != 0) {
            return;
        }
        forEachTouching(rb.id, [&](b2ShapeId other, Vec2, const b2Manifold&) {
            if (!b2Shape_IsSensor(other) && b2Shape_GetFilter(other).groupIndex != rigGroup(rig->player)) {
                rig->grounded = 1;
            }
        });
    });
}

void rigMoveSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = tuningOf(w);
    const CoreTuning& c = t.core;
    w.query<Rig, PlayerInput, RigidBody, Pose>().each([&](ecs::Entity e, Rig& rig, const PlayerInput& in,
                                                          const RigidBody& rb, const Pose& pose) {
        rig.jumpCooldown -= ctx.dt;
        rig.breakCooldown -= ctx.dt;
        if (rig.needsRespawn != 0) {
            return;
        }
        const f32 axis = axisToFloat(in.now.moveX);
        if (std::fabs(axis) > kMoveDeadZone) {
            const f32 dir = axis > 0.0f ? 1.0f : -1.0f;
            const f32 maxSpeed = c.maxMoveSpeed * std::min(1.0f, std::sqrt(c.speedMassRef / rig.totalMass));
            if (b2Body_GetLinearVelocity(rb.id).x * dir < maxSpeed) {
                const f32 accel = c.moveAccel * (rig.grounded != 0 ? 1.0f : c.airAccelRatio);
                b2Body_ApplyForceToCenter(rb.id, b2Vec2{dir * accel * rig.totalMass, 0.0f}, true);
            }
        }
        if (held(in.now, kButtonJump) && rig.jumpCooldown <= 0.0f && rig.grounded != 0) {
            rig.jumpCooldown = c.jumpCooldown;
            jump(w, e, pose, c);
            pushEvent(w, GameEventType::Jump, rig.player, pose.position);
        }
    });
}

namespace {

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
        pushEvent(w, GameEventType::Piston, w.get<Rig>(p.owner)->player, w.get<Pose>(e)->position,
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
    const Tuning& t = tuningOf(w);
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
                pushEvent(w, GameEventType::Piston, rig->player, w.get<Pose>(e)->position,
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
                pushEvent(w, GameEventType::Piston, rig->player, w.get<Pose>(e)->position,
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

void magnetPullSystem(ecs::World& w, const ecs::TickContext&) {
    struct Pull {
        Vec2 at;
        b2BodyId body;
        ecs::Entity owner;
    };
    FixedVector<Pull, kMaxMagnets> magnets;
    w.query<Magnet, RigPart, RigidBody, Pose>().each(
        [&](ecs::Entity, const Magnet& m, const RigPart& p, const RigidBody& rb, const Pose& pose) {
            if (m.on != 0 && !magnets.full() && w.has<Rig>(p.owner)) {
                magnets.push_back(Pull{pose.position, rb.id, p.owner});
            }
        });
    if (magnets.empty()) {
        return;
    }
    const PartStats& s = partStats(tuningOf(w), PartType::Magnet);
    // Every body of another rig or of a loose piece within reach is pulled in; the magnet is
    // pulled back just as hard, so a light rig drags itself to a heavy one.
    w.query<RigPart, RigidBody, Pose>().each(
        [&](ecs::Entity e, const RigPart& p, const RigidBody& rb, const Pose& pose) {
            for (const Pull& m : magnets) {
                const Vec2 off = m.at - pose.position;
                const f32 dist = std::sqrt(lengthSq(off));
                if (p.owner == m.owner || dist >= s.reach || dist < kMagnetMinDistance) {
                    continue;
                }
                // Loose pieces lie flat on the floor: pulled harder, or the floor's friction wins.
                const f32 loose = w.has<Debris>(e) ? kMagnetLooseBoost : 1.0f;
                const f32 accel = loose * s.pull * (1.0f - kMagnetFalloff * dist / s.reach);
                const Vec2 f = off * (accel * b2Body_GetMass(rb.id) / dist);
                b2Body_ApplyForceToCenter(rb.id, b2Vec2{f.x, f.y}, true);
                b2Body_ApplyForceToCenter(m.body, b2Vec2{-f.x, -f.y}, true);
            }
        });
}

void hornBlastSystem(ecs::World& w, const ecs::TickContext&) {
    struct Blast {
        Vec2 at;
        ecs::Entity owner;
    };
    // One blast per rig per tick: a rig covered in horns is louder, not stronger.
    FixedVector<Blast, kMaxRigs> blasts;
    w.query<Horn, RigPart, Pose>().each([&](ecs::Entity, Horn& h, const RigPart& p, const Pose& pose) {
        if (h.fired == 0) {
            return;
        }
        h.fired = 0;
        const bool counted =
            std::any_of(blasts.begin(), blasts.end(), [&](const Blast& b) { return b.owner == p.owner; });
        if (!counted && !blasts.full()) {
            blasts.push_back(Blast{pose.position, p.owner});
        }
    });
    if (blasts.empty()) {
        return;
    }
    const PartStats& s = partStats(tuningOf(w), PartType::Horn);
    w.query<Rig, RigidBody, Pose>().each([&](ecs::Entity e, const Rig& rig, const RigidBody& rb,
                                             const Pose& pose) {
        for (const Blast& b : blasts) {
            const Vec2 off = pose.position - b.at;
            const f32 dist = std::sqrt(lengthSq(off));
            if (b.owner == e || dist >= s.honkRadius) {
                continue;
            }
            const Vec2 dir = dist > kHonkMinDistance ? off * (1.0f / dist) : Vec2{0.0f, 1.0f};
            const f32 impulse = s.knockback * rig.totalMass * (1.0f - kHonkFalloff * dist / s.honkRadius);
            b2Body_ApplyLinearImpulseToCenter(rb.id, b2Vec2{dir.x * impulse, (dir.y + kPunchLift) * impulse},
                                              true);
        }
    });
}

void hitAccumulateSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = tuningOf(w);
    const HitScaleTuning& k = t.hitScale;
    w.query<RigPart, RigidBody, PartStress>().each(
        [&](ecs::Entity, const RigPart& p, const RigidBody& rb, PartStress& stress) {
            Rig* rig = w.get<Rig>(p.owner);
            if (rig == nullptr) {
                return;
            }
            forEachTouching(rb.id, [&](b2ShapeId other, Vec2 at, const b2Manifold& m) {
                const b2BodyId otherBody = b2Shape_GetBody(other);
                const b2BodyType type = b2Body_GetType(otherBody);
                if (type == b2_staticBody || b2Shape_IsSensor(other)) {
                    return; // terrain: landing never breaks anything
                }
                f32 impulse = 0.0f;
                for (int i = 0; i < m.pointCount; ++i) {
                    impulse += m.points[i].totalNormalImpulse + std::fabs(m.points[i].tangentImpulse);
                }
                f32 scale = 1.0f;
                if (type == b2_kinematicBody) {
                    scale = k.hazard;
                    rig->hazardTouch = 1;
                } else {
                    const ecs::Entity oe = physics::entityOf(other);
                    const RigPart* op = w.alive(oe) ? w.get<RigPart>(oe) : nullptr;
                    if (op != nullptr) {
                        if (op->owner == p.owner) {
                            return;
                        }
                        if (const Rig* attacker = w.get<Rig>(op->owner)) {
                            scale = k.rig * (op->node == kCoreParent ? 1.0f : partStats(t, op->type).damage);
                            if (impulse >= t.attackImpulseMin) { // credit for knocking this rig out
                                reportHit(w, *rig, attacker->player, hitPart(*op), at, ctx.tick);
                                rig->lastHitBy = attacker->player;
                                rig->lastHitPart = hitPart(*op);
                                rig->lastHitTick = ctx.tick;
                            }
                        } else if (const DebrisCluster* dc = w.get<DebrisCluster>(op->owner)) {
                            scale = dc->formerOwner == rig->player ? k.ownDebris : k.debris;
                        }
                    } else if (const HitSource* hs = w.alive(oe) ? w.get<HitSource>(oe) : nullptr) {
                        scale = hs->scale;
                    }
                    if (const DroppedBy* by = w.alive(oe) ? w.get<DroppedBy>(oe) : nullptr;
                        by != nullptr && by->player != rig->player) {
                        rig->lastHitBy = by->player;
                        rig->lastHitPart = 0xff;
                        rig->lastHitTick = ctx.tick;
                    }
                }
                stress.hitImpulse += impulse * scale;
            });
        });
}

void gripSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = tuningOf(w);
    const b2WorldId world = ecs::singleton<physics::PhysicsWorld>(w).id;
    w.query<RigPart, RigidBody, Grip>().each(
        [&](ecs::Entity, const RigPart& p, const RigidBody& rb, Grip& g) {
            const Rig* rig = w.get<Rig>(p.owner);
            g.cooldown -= ctx.dt;
            if (!b2Joint_IsValid(g.joint)) {
                g.joint = b2_nullJointId; // the held body was destroyed
            }
            if (rig == nullptr) {
                return;
            }
            const PartStats& s = partStats(t, p.type);
            if (g.closed != 0 && B2_IS_NULL(g.joint) && g.cooldown <= 0.0f) {
                bool grabbed = false;
                forEachTouching(rb.id, [&](b2ShapeId other, Vec2 contact, const b2Manifold&) {
                    if (grabbed || b2Shape_IsSensor(other) ||
                        b2Shape_GetFilter(other).groupIndex == rigGroup(rig->player)) {
                        return;
                    }
                    g.joint = weldAt(world, rb.id, b2Shape_GetBody(other), contact);
                    grabbed = true;
                    pushEvent(w, GameEventType::Grab, rig->player, contact, static_cast<u8>(PartType::Claw));
                });
                return;
            }
            if (B2_IS_NON_NULL(g.joint) &&
                tornLoose(g.joint, rig->totalMass, s.grabDv * t.breakMultiplier, ctx.dt)) {
                releaseGrip(g);
                g.cooldown = s.regrabDelay;
            }
        });
}

void suctionSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = tuningOf(w);
    const PartStats& s = partStats(t, PartType::Suction);
    const b2WorldId world = ecs::singleton<physics::PhysicsWorld>(w).id;
    w.query<RigPart, RigidBody, Suction>().each(
        [&](ecs::Entity, const RigPart& p, const RigidBody& rb, Suction& cup) {
            if (!b2Joint_IsValid(cup.joint)) {
                cup.joint = b2_nullJointId; // the surface went away
            }
            cup.rest = std::max(0.0f, cup.rest - ctx.dt);
            const Rig* rig = w.get<Rig>(p.owner);
            const bool stuck = B2_IS_NON_NULL(cup.joint);
            if (stuck) {
                cup.stuck += ctx.dt;
                // Let go when the key is released, the time is up, it is torn off, or the foot came off its
                // rig.
                if (rig == nullptr || cup.want == 0 || cup.stuck >= s.holdTime ||
                    tornLoose(cup.joint, rig->totalMass, s.grabDv * t.breakMultiplier, ctx.dt)) {
                    b2DestroyJoint(cup.joint);
                    cup.joint = b2_nullJointId;
                    cup.rest = s.regrabDelay;
                }
                return;
            }
            cup.stuck = 0.0f;
            if (rig == nullptr || cup.want == 0 || cup.rest > 0.0f) {
                return;
            }
            // Only the level sticks: floors, walls, hazards. Rigs and loose pieces are the claw's job.
            forEachTouching(rb.id, [&](b2ShapeId other, Vec2 contact, const b2Manifold&) {
                const b2BodyId surface = b2Shape_GetBody(other);
                if (B2_IS_NON_NULL(cup.joint) || b2Shape_IsSensor(other) ||
                    b2Body_GetType(surface) == b2_dynamicBody) {
                    return;
                }
                cup.joint = weldAt(world, surface, rb.id, contact);
                pushEvent(w, GameEventType::Grab, rig->player, contact, static_cast<u8>(PartType::Suction));
            });
        });
}

void tapeSystem(ecs::World& w, const ecs::TickContext&) {
    const PartStats& s = partStats(tuningOf(w), PartType::Tape);
    const b2WorldId world = ecs::singleton<physics::PhysicsWorld>(w).id;
    w.query<Tape>().each([](ecs::Entity, Tape& tape) { tape.count = 0; });
    // Pieces whose weld, roll or rig is gone drop off and collide with their old rig again.
    std::array<ecs::Entity, kMaxTapedPieces> dropped{};
    u32 droppedCount = 0;
    w.query<TapedTo, RigPart>().each([&](ecs::Entity e, const TapedTo& taped, const RigPart&) {
        Tape* tape = w.alive(taped.tape) ? w.get<Tape>(taped.tape) : nullptr;
        const RigPart* roll = tape != nullptr ? w.get<RigPart>(taped.tape) : nullptr;
        if (tape != nullptr && roll != nullptr && w.has<Rig>(roll->owner) && b2Joint_IsValid(taped.joint)) {
            ++tape->count;
            return;
        }
        if (b2Joint_IsValid(taped.joint)) {
            b2DestroyJoint(taped.joint);
        }
        if (droppedCount < dropped.size()) {
            dropped[droppedCount++] = e;
        }
    });
    for (u32 i = 0; i < droppedCount; ++i) {
        const ecs::Entity cluster = w.get<RigPart>(dropped[i])->owner;
        if (const DebrisCluster* dc = w.get<DebrisCluster>(cluster)) {
            setAssemblyGroup(w, cluster, dc->group);
        }
        w.remove<TapedTo>(dropped[i]);
    }
    struct Catch {
        ecs::Entity tape;
        ecs::Entity piece;
        b2JointId joint;
    };
    std::array<Catch, kMaxTapedPieces> caught{};
    u32 caughtCount = 0;
    const u8 slots = static_cast<u8>(std::max(0.0f, s.slots));
    w.query<Tape, RigPart, RigidBody>().each(
        [&](ecs::Entity e, Tape& tape, const RigPart& p, const RigidBody& rb) {
            const Rig* rig = w.get<Rig>(p.owner);
            if (rig == nullptr) {
                return;
            }
            forEachTouching(rb.id, [&](b2ShapeId other, Vec2 contact, const b2Manifold&) {
                const ecs::Entity piece = physics::entityOf(b2Shape_GetBody(other));
                if (tape.count >= slots || caughtCount == caught.size() || !w.alive(piece) ||
                    !w.has<Debris>(piece) || w.has<TapedTo>(piece)) {
                    return;
                }
                for (u32 i = 0; i < caughtCount; ++i) {
                    if (caught[i].piece == piece) {
                        return; // two rolls touched it this tick
                    }
                }
                const b2JointId joint = weldAt(world, rb.id, b2Shape_GetBody(other), contact);
                caught[caughtCount++] = Catch{e, piece, joint};
                ++tape.count;
                // The piece joins the rig's collision group so it does not grind against the rig.
                setAssemblyGroup(w, w.get<RigPart>(piece)->owner, rigGroup(rig->player));
                pushEvent(w, GameEventType::Grab, rig->player, contact, static_cast<u8>(PartType::Tape));
            });
        });
    for (u32 i = 0; i < caughtCount; ++i) {
        w.add<TapedTo>(caught[i].piece, TapedTo{caught[i].tape, caught[i].joint});
    }
}

void breakSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = tuningOf(w);
    const u64 tick = ecs::singleton<ArenaState>(w).tick;
    struct Candidate {
        ecs::Entity rig;
        ecs::Entity part;
        f32 stress = 0.0f;
    };
    std::array<Candidate, kMaxRigs> worst{};
    u32 worstCount = 0;
    w.query<RigPart, PartJoint, RigidBody, PartStress>().each(
        [&](ecs::Entity e, const RigPart& p, const PartJoint& j, const RigidBody& rb, PartStress& ps) {
            const Rig* rig = w.get<Rig>(p.owner);
            if (rig == nullptr) {
                ps.hitImpulse = 0.0f;
                return;
            }
            const PartStats& s = partStats(t, p.type);
            const b2Vec2 f = b2Joint_GetConstraintForce(j.id);
            f32 linear = std::sqrt(f.x * f.x + f.y * f.y);
            if (partGeometry(p.type).joint == JointKind::Prismatic) {
                // Along the axis the load comes from the part's own motor and end stops.
                const b2Vec2 axis = b2Body_GetWorldVector(rb.id, b2Vec2{1.0f, 0.0f});
                linear = std::fabs(f.x * -axis.y + f.y * axis.x);
            }
            const f32 angular = std::fabs(b2Joint_GetConstraintTorque(j.id)) / s.lever;
            const f32 jointScale = rig->hazardTouch != 0 ? t.hitScale.hazardJoint : 1.0f;
            const f32 jointStress = std::max(linear, angular) * ctx.dt * jointScale /
                                    (ps.breakMass * s.breakDv * t.breakMultiplier);
            const f32 hitStress = ps.hitImpulse / (b2Body_GetMass(rb.id) * s.hitDv * t.breakMultiplier);
            ps.hitImpulse = 0.0f;
            const f32 stress = std::max(jointStress, hitStress);
            ps.stress = std::max(stress, ps.stress - t.stressDecayPerSec * ctx.dt);
            const f32 age = static_cast<f32>(tick - ps.spawnTick) * ctx.dt;
            if (stress <= 1.0f || age <= t.breakGraceSeconds || rig->breakCooldown > 0.0f) {
                return;
            }
            u32 slot = 0;
            while (slot < worstCount && worst[slot].rig != p.owner) {
                ++slot;
            }
            if (slot == worstCount) {
                if (worstCount == kMaxRigs) {
                    return;
                }
                worst[worstCount++] = Candidate{p.owner, e, stress};
            } else if (stress > worst[slot].stress) {
                worst[slot] = Candidate{p.owner, e, stress};
            }
        });
    for (u32 i = 0; i < worstCount; ++i) {
        detachPart(w, worst[i].part);
        w.get<Rig>(worst[i].rig)->breakCooldown = t.breakCooldownSeconds;
    }
    w.query<Rig>().each([](ecs::Entity, Rig& r) { r.hazardTouch = 0; });
}

ecs::Entity detachPart(ecs::World& w, ecs::Entity part) {
    const Tuning& t = tuningOf(w);
    ArenaState& arena = ecs::singleton<ArenaState>(w);
    const RigPart start = *w.get<RigPart>(part);
    NUTS_BOLTS_ASSERT(start.node != kCoreParent, "the core cannot break off");
    const ecs::Entity rig = start.owner;
    const u8 player = w.get<Rig>(rig)->player;
    if (const PartJoint* j = w.get<PartJoint>(part); j != nullptr && b2Joint_IsValid(j->id)) {
        b2DestroyJoint(j->id);
    }
    w.get<PartJoint>(part)->id = b2_nullJointId;

    Blueprint& design = w.get<RigDesign>(rig)->blueprint;
    const u32 oldCount = design.count;
    Blueprint sub;
    NodeRemap remap{};
    removeSubtree(design, start.node, &sub, &remap);
    NodeRemap toSub{};
    i8 next = 0;
    for (u32 i = 0; i < oldCount; ++i) {
        toSub[i] = remap[i] == kNoNode ? next++ : static_cast<i8>(kNoNode);
    }

    const i32 group =
        -(kDebrisGroupBase + static_cast<i32>(arena.nextClusterId++ % static_cast<u32>(kDebrisGroupSpan)));
    const u64 bornTick = arena.tick;
    // No component reference is held past this point: spawn and add are structural changes.
    const ecs::Entity cluster = w.spawn();

    std::array<ecs::Entity, kMaxParts> moved{};
    u32 movedCount = 0;
    w.query<RigPart, RigidBody>().each([&](ecs::Entity e, RigPart& p, const RigidBody& rb) {
        if (p.owner != rig || p.node == kCoreParent) {
            return;
        }
        const u32 old = static_cast<u32>(p.node);
        if (remap[old] != kNoNode) {
            p.node = remap[old];
            return;
        }
        p.owner = cluster;
        p.node = toSub[old];
        p.active = 0;
        if (e == part) {
            p.parent = ecs::Entity{};
        }
        setGroup(rb.id, group);
        moved[movedCount++] = e;
    });
    for (u32 i = 0; i < movedCount; ++i) {
        const ecs::Entity e = moved[i];
        if (const PartJoint* j = w.get<PartJoint>(e)) {
            disableMotor(j->id);
        }
        if (Grip* g = w.get<Grip>(e)) {
            releaseGrip(*g);
            g->closed = 0;
        }
        w.get<PartStress>(e)->stress = 0.0f;
        w.add<Debris>(e);
    }
    w.add<DebrisCluster>(cluster, DebrisCluster{sub, part, bornTick, group, player});

    recomputeRigMass(w, rig);
    ++w.get<Rig>(rig)->breakCount;
    pushEvent(w, GameEventType::Break, player, w.get<Pose>(part)->position,
              static_cast<u8>(w.get<RigPart>(part)->type));

    // Keep the number of clusters bounded so Box2D's own allocations stay bounded (spec 3.7).
    u32 clusters = 0;
    ecs::Entity oldest;
    u64 oldestTick = ~u64{0};
    w.query<DebrisCluster>().each([&](ecs::Entity e, const DebrisCluster& dc) {
        ++clusters;
        if (dc.bornTick < oldestTick) {
            oldestTick = dc.bornTick;
            oldest = e;
        }
    });
    if (clusters > static_cast<u32>(t.maxDebrisClusters) && oldest != cluster) {
        destroyAssembly(w, oldest);
    }
    return cluster;
}

bool attachCluster(ecs::World& w, ecs::Entity rig, ecs::Entity cluster) {
    const Tuning& t = tuningOf(w);
    Blueprint& design = w.get<RigDesign>(rig)->blueprint;
    const DebrisCluster dc = *w.get<DebrisCluster>(cluster);
    if (static_cast<u32>(design.count) + dc.blueprint.count >
        std::min(kMaxParts, static_cast<u32>(t.maxParts))) {
        return false;
    }
    const Vec2 target = w.get<Pose>(dc.root)->position;
    i32 bestParent = kNoNode;
    u32 bestSocket = 0;
    f32 bestD = 1e30f;
    bool found = false;
    std::array<ecs::Entity, kMaxParts + 1> bodies{};
    u32 n = 0;
    w.query<RigPart>().each([&](ecs::Entity e, const RigPart& p) {
        if (p.owner == rig) {
            bodies[n++] = e;
        }
    });
    for (u32 b = 0; b < n; ++b) {
        const i32 node = w.get<RigPart>(bodies[b])->node;
        const u32 sockets = socketCount(design, node);
        for (u32 s = 0; s < sockets; ++s) {
            if (childAt(design, node, s) != kNoNode) {
                continue;
            }
            const Vec2 d = socketPose(w, bodies[b], s).position - target;
            if (lengthSq(d) < bestD) {
                bestD = lengthSq(d);
                bestParent = node;
                bestSocket = s;
                found = true;
            }
        }
    }
    if (!found) {
        return false;
    }
    Blueprint piece = dc.blueprint;
    const u8 picker = w.get<Rig>(rig)->player;
    if (dc.formerOwner != picker) {
        markFree(piece); // scavenged: someone else paid for it. Your own parts back cost as before.
    }
    if (isActuated(piece.nodes[0].type) && !hasBinding(piece.nodes[0])) {
        piece.nodes[0].bind[leastUsedKey(design)] = 1;
    }
    i32 root = kNoNode;
    if (graft(design, bestParent, bestSocket, piece, &root) != EditResult::Ok) {
        return false;
    }
    destroyAssembly(w, cluster);
    spawnRigNodes(w, rig, root);
    recomputeRigMass(w, rig);
    pushEvent(w, GameEventType::Attach, picker, target);
    return true;
}

void pickupSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = tuningOf(w);
    struct Pick {
        ecs::Entity rig;
        ecs::Entity cluster;
    };
    std::array<Pick, kMaxRigs> picks{};
    u32 pickCount = 0;
    // Loose this many ticks, a piece goes back to the rig that lost it on touch.
    const u64 settleTicks = ctx.dt > 0.0f ? static_cast<u64>(std::max(0.0f, t.autoPickupDelay) / ctx.dt) : 0u;
    w.query<Rig, PlayerInput, Pose>().each([&](ecs::Entity e, Rig& rig, const PlayerInput& in,
                                               const Pose& pose) {
        if (pickCount == kMaxRigs) {
            return;
        }
        // Holding pick grabs the nearest piece in reach, anyone's; without it a rig only takes
        // back its own pieces, by touching them.
        rig.pickHold = held(in.now, kButtonPick) ? rig.pickHold + ctx.dt : 0.0f;
        const bool reaching = rig.pickHold >= t.scavengeHoldSeconds;
        if (reaching) {
            rig.pickHold = 0.0f;
        }
        const f32 reach = reaching ? t.scavengeRadius : t.autoPickupRadius;
        ecs::Entity best;
        f32 bestD = reach * reach;
        // Only pieces that fit the part limit: the nearest one that does not must not hide the rest.
        const u32 limit = std::min(kMaxParts, static_cast<u32>(t.maxParts));
        const u32 count = w.get<RigDesign>(e)->blueprint.count;
        const u32 room = count < limit ? limit - count : 0u;
        w.query<RigPart, Pose, Debris>().each([&](ecs::Entity, const RigPart& p, const Pose& piece, Debris&) {
            const f32 d = lengthSq(piece.position - pose.position);
            const DebrisCluster* dc = w.get<DebrisCluster>(p.owner);
            if (d >= bestD || dc == nullptr || dc->blueprint.count > room) {
                return;
            }
            const bool takeBack = dc->formerOwner == rig.player && ctx.tick >= dc->bornTick + settleTicks;
            if (reaching || takeBack) {
                bestD = d;
                best = p.owner;
            }
        });
        if (!best.isNull()) {
            picks[pickCount++] = Pick{e, best};
        }
    });
    for (u32 i = 0; i < pickCount; ++i) {
        if (w.alive(picks[i].cluster)) { // two rigs may reach for the same piece
            attachCluster(w, picks[i].rig, picks[i].cluster);
        }
    }
}

void cleanupSystem(ecs::World& w, const ecs::TickContext&) {
    const Tuning& t = tuningOf(w);
    const f32 killY = ecs::singleton<ArenaState>(w).killY;
    w.query<RigidBody>().each([&](ecs::Entity, const RigidBody& rb) {
        if (b2Body_GetType(rb.id) != b2_dynamicBody) {
            return;
        }
        const b2Vec2 v = b2Body_GetLinearVelocity(rb.id);
        const f32 speed = std::sqrt(v.x * v.x + v.y * v.y);
        if (speed > t.maxLinearSpeed) {
            const f32 k = t.maxLinearSpeed / speed;
            b2Body_SetLinearVelocity(rb.id, b2Vec2{v.x * k, v.y * k});
        }
        const f32 spin = b2Body_GetAngularVelocity(rb.id);
        if (std::fabs(spin) > t.maxAngularSpeed) {
            b2Body_SetAngularVelocity(rb.id, spin > 0.0f ? t.maxAngularSpeed : -t.maxAngularSpeed);
        }
    });
    std::array<ecs::Entity, 32> lost{};
    u32 lostCount = 0;
    w.query<DebrisCluster>().each([&](ecs::Entity e, const DebrisCluster& dc) {
        const Pose* p = w.get<Pose>(dc.root);
        if ((p == nullptr || p->position.y < killY || !finite(p->position)) && lostCount < lost.size()) {
            lost[lostCount++] = e;
        }
    });
    for (u32 i = 0; i < lostCount; ++i) {
        destroyAssembly(w, lost[i]);
    }
    w.query<Rig, Pose>().each([&](ecs::Entity, Rig& rig, const Pose& p) {
        if (p.position.y < killY || !finite(p.position)) {
            rig.needsRespawn = 1;
        }
    });
}

void addRigSystems(ecs::Scheduler& s) {
    s.add(ecs::Phase::Input, "beginTick", &beginTickSystem);
    s.add(ecs::Phase::Input, "readPlayerInput", &input::readPlayerInputSystem);
    s.add(ecs::Phase::PreSim, "rigGround", &rigGroundSystem);
    s.add(ecs::Phase::PreSim, "rigMove", &rigMoveSystem);
    s.add(ecs::Phase::PreSim, "partDrive", &partDriveSystem);
    s.add(ecs::Phase::PreSim, "hornBlast", &hornBlastSystem);
    s.add(ecs::Phase::PreSim, "magnetPull", &magnetPullSystem);
    physics::addPhysicsSystems(s);
    s.add(ecs::Phase::PostSim, "hitAccumulate", &hitAccumulateSystem);
    s.add(ecs::Phase::PostSim, "grip", &gripSystem);
    s.add(ecs::Phase::PostSim, "suction", &suctionSystem);
    s.add(ecs::Phase::PostSim, "tape", &tapeSystem);
    s.add(ecs::Phase::PostSim, "break", &breakSystem);
    s.add(ecs::Phase::PostSim, "pickup", &pickupSystem);
    s.add(ecs::Phase::PostSim, "cleanup", &cleanupSystem);
}

void registerRigComponents(ecs::World& w) {
    w.registerComponent<Rig>("Rig");
    w.registerComponent<RigDesign>("RigDesign");
    w.registerComponent<RigPart>("RigPart");
    w.registerComponent<PartJoint>("PartJoint");
    w.registerComponent<PartStress>("PartStress");
    w.registerComponent<Thruster>("Thruster");
    w.registerComponent<Grip>("Grip");
    w.registerComponent<Punch>("Punch");
    w.registerComponent<Debris>("Debris");
    w.registerComponent<DebrisCluster>("DebrisCluster");
    w.registerComponent<HitSource>("HitSource");
    w.registerComponent<DroppedBy>("DroppedBy");
    w.registerComponent<GameEvents>("GameEvents");
    w.registerComponent<ActiveTuning>("ActiveTuning");
    w.registerComponent<ArenaState>("ArenaState");
    w.registerComponent<Horn>("Horn");
    w.registerComponent<Magnet>("Magnet");
    w.registerComponent<Suction>("Suction");
    w.registerComponent<Tape>("Tape");
    w.registerComponent<TapedTo>("TapedTo");
}

} // namespace nuts_bolts::game
