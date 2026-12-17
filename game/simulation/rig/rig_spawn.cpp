#include "rig/rig_spawn.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "core/assert.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "input/player_input.hpp"
#include "physics/physics_systems.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

constexpr f32 kSpawnLift = 5.0f;
constexpr f32 kGroundClearance = 0.12f;
constexpr f32 kRestitution = 0.05f;
constexpr f32 kAngularDamping = 0.05f;
constexpr int kMaxShapesPerBody = 8;

b2ShapeDef makeShapeDef(f32 density, f32 friction, i32 group) {
    b2ShapeDef def = b2DefaultShapeDef();
    def.density = density;
    def.material.friction = friction;
    def.material.restitution = kRestitution;
    def.filter.groupIndex = group;
    def.enableHitEvents = true;
    return def;
}

void addPartShapes(b2BodyId body, PartType type, const PartStats& stats, i32 group) {
    const PartGeometry& g = getPartGeometry(type);
    const b2ShapeDef def = makeShapeDef(stats.density, stats.friction, group);
    for (u32 i = 0; i < g.shapeCount; ++i) {
        const PartShape& s = g.shapes[i];
        if (s.isCircle) {
            const b2Circle c{physics::toB2(s.center), s.halfWidth};
            b2CreateCircleShape(body, &def, &c);
        } else {
            const b2Polygon p =
                b2MakeOffsetBox(s.halfWidth, s.halfHeight, physics::toB2(s.center), b2Rot_identity);
            b2CreatePolygonShape(body, &def, &p);
        }
    }
}

// Spec 1.5: a child may weigh at most massRatioLimit times its parent, which keeps long
// chains from exploding in the solver. Heavier parts are made less dense.
void clampMassRatio(b2BodyId body, b2BodyId parent, f32 limit) {
    const f32 maxMass = limit * b2Body_GetMass(parent);
    const f32 mass = b2Body_GetMass(body);
    if (mass <= maxMass) {
        return;
    }
    const f32 k = maxMass / mass;
    std::array<b2ShapeId, kMaxShapesPerBody> shapes{};
    const int n = b2Body_GetShapes(body, shapes.data(), kMaxShapesPerBody);
    for (int i = 0; i < n; ++i) {
        b2Shape_SetDensity(shapes[static_cast<u32>(i)], b2Shape_GetDensity(shapes[static_cast<u32>(i)]) * k,
                           false);
    }
    b2Body_UpdateMassFromShapes(body);
}

Vec2 rotateVec(Vec2 v, f32 angle) {
    const b2Rot q = b2MakeRot(angle);
    return Vec2{q.c * v.x - q.s * v.y, q.s * v.x + q.c * v.y};
}

Socket getLocalSocket(const Tuning& t, const RigPart& part, u32 socket) {
    return part.node == kCoreParent ? getCoreSocket(t.core.radius, socket)
                                    : getPartGeometry(part.type).sockets[socket];
}

b2JointId createJoint(b2WorldId world, JointType type, const PartStats& stats, b2BodyId parent,
                      b2BodyId child, Vec2 parentLocalAnchor, f32 socketAngle, Vec2 childLocalAnchor,
                      ecs::Entity owner) {
    b2JointDef base{};
    base.bodyIdA = parent;
    base.bodyIdB = child;
    base.localFrameA = b2Transform{physics::toB2(parentLocalAnchor), b2MakeRot(socketAngle)};
    base.localFrameB = b2Transform{physics::toB2(childLocalAnchor), b2Rot_identity};
    base.userData = physics::toUserData(owner);
    switch (type) {
    case JointType::Revolute: {
        b2RevoluteJointDef def = b2DefaultRevoluteJointDef();
        def.base.bodyIdA = base.bodyIdA;
        def.base.bodyIdB = base.bodyIdB;
        def.base.localFrameA = base.localFrameA;
        def.base.localFrameB = base.localFrameB;
        def.base.userData = base.userData;
        def.enableLimit = stats.limit > 0.0f;
        def.lowerAngle = -stats.limit;
        def.upperAngle = stats.limit;
        def.enableMotor = true;
        def.maxMotorTorque = 0.0f;
        return b2CreateRevoluteJoint(world, &def);
    }
    case JointType::Prismatic: {
        b2PrismaticJointDef def = b2DefaultPrismaticJointDef();
        def.base.bodyIdA = base.bodyIdA;
        def.base.bodyIdB = base.bodyIdB;
        def.base.localFrameA = base.localFrameA;
        def.base.localFrameB = base.localFrameB;
        def.base.userData = base.userData;
        def.enableLimit = true;
        def.lowerTranslation = 0.0f;
        def.upperTranslation = stats.stroke;
        def.enableMotor = true;
        def.maxMotorForce = 0.0f;
        return b2CreatePrismaticJoint(world, &def);
    }
    case JointType::Weld: {
        b2WeldJointDef def = b2DefaultWeldJointDef();
        def.base.bodyIdA = base.bodyIdA;
        def.base.bodyIdB = base.bodyIdB;
        def.base.localFrameA = base.localFrameA;
        def.base.localFrameB = base.localFrameB;
        def.base.userData = base.userData;
        return b2CreateWeldJoint(world, &def);
    }
    }
    return b2_nullJointId;
}

// Node index -> body entity for one assembly. Unfilled entries are null.
struct NodeBodies {
    ecs::Entity core;
    std::array<ecs::Entity, kMaxParts> parts{};
};

NodeBodies collectBodies(ecs::World& w, ecs::Entity owner) {
    NodeBodies out;
    w.query<RigPart>().each([&](ecs::Entity e, const RigPart& p) {
        if (p.owner != owner) {
            return;
        }
        if (p.node == kCoreParent) {
            out.core = e;
        } else {
            out.parts[static_cast<u32>(p.node)] = e;
        }
    });
    return out;
}

} // namespace

SocketPose getSocketPose(ecs::World& w, ecs::Entity body, u32 socket) {
    const Tuning& t = ecs::getSingleton<ActiveTuning>(w).value;
    const RigPart& part = *w.get<RigPart>(body);
    const Pose pose = physics::readPose(w.get<RigidBody>(body)->id);
    const Socket s = getLocalSocket(t, part, socket);
    return SocketPose{pose.position + rotateVec(s.position, pose.angle), pose.angle + s.angle};
}

void spawnRigNodes(ecs::World& w, ecs::Entity rig, i32 firstNode) {
    const Tuning& t = ecs::getSingleton<ActiveTuning>(w).value;
    const b2WorldId world = ecs::getSingleton<physics::PhysicsWorld>(w).id;
    const u64 tick = ecs::getSingleton<ArenaState>(w).tick;
    const Rig& rigState = *w.get<Rig>(rig);
    const u8 player = rigState.player;
    const Blueprint bp = w.get<RigDesign>(rig)->blueprint;
    NodeBodies bodies = collectBodies(w, rig);
    for (u32 i = static_cast<u32>(firstNode); i < bp.count; ++i) {
        const PartNode& node = bp.nodes[i];
        const ecs::Entity parentEntity =
            node.parent == kCoreParent ? bodies.core : bodies.parts[static_cast<u32>(node.parent)];
        NUTS_BOLTS_ASSERT(!parentEntity.isNull(), "parent body must exist before its child");
        const b2BodyId parentBody = w.get<RigidBody>(parentEntity)->id;
        const SocketPose sp = getSocketPose(w, parentEntity, node.socket);
        const PartGeometry& g = getPartGeometry(node.type);
        const PartStats& stats = getPartStats(t, node.type);
        const Vec2 dir{std::cos(sp.angle), std::sin(sp.angle)};
        const Vec2 origin = sp.position + dir * g.offset;

        const ecs::Entity e = w.spawn();
        b2BodyDef bd = b2DefaultBodyDef();
        bd.type = b2_dynamicBody;
        bd.position = physics::toB2(origin);
        bd.rotation = b2MakeRot(sp.angle);
        bd.angularDamping = kAngularDamping;
        bd.linearVelocity = b2Body_GetWorldPointVelocity(parentBody, physics::toB2(origin));
        bd.angularVelocity = b2Body_GetAngularVelocity(parentBody);
        bd.userData = physics::toUserData(e);
        const b2BodyId body = b2CreateBody(world, &bd);
        addPartShapes(body, node.type, stats, getRigGroup(player));
        clampMassRatio(body, parentBody, t.massRatioLimit);

        // Revolute parts pivot at their own origin; prismatic and welded parts at the socket.
        const RigPart& parentPart = *w.get<RigPart>(parentEntity);
        const Socket local = getLocalSocket(t, parentPart, node.socket);
        const bool isPivotAtOrigin = g.joint == JointType::Revolute;
        const Vec2 parentAnchor =
            isPivotAtOrigin ? local.position + Vec2{std::cos(local.angle), std::sin(local.angle)} * g.offset
                            : local.position;
        const Vec2 childAnchor = isPivotAtOrigin ? Vec2{} : Vec2{-g.offset, 0.0f};
        const b2JointId joint =
            createJoint(world, g.joint, stats, parentBody, body, parentAnchor, local.angle, childAnchor, e);

        w.add<RigPart>(e, RigPart{rig, parentEntity, static_cast<i8>(i), node.type, 0, 0});
        w.add<RigidBody>(e, RigidBody{body});
        w.add<Pose>(e, physics::readPose(body));
        w.add<PartJoint>(e, PartJoint{joint});
        w.add<PartStress>(e, PartStress{0.0f, 0.0f, 1.0f, tick});
        if (g.drive == DriveType::Thrust || g.drive == DriveType::Buoyant) {
            w.add<Thruster>(e, Thruster{stats.fuel, 0});
        } else if (g.drive == DriveType::Grab) {
            w.add<Grip>(e, Grip{b2_nullJointId, 0.0f, 0});
        } else if (g.drive == DriveType::Punch) {
            w.add<Punch>(e, Punch{-stats.punchTime, 1});
        } else if (g.drive == DriveType::Honk) {
            w.add<Horn>(e, Horn{0.0f, 0});
        } else if (g.drive == DriveType::Magnet) {
            w.add<Magnet>(e, Magnet{0});
        } else if (g.drive == DriveType::Suction) {
            w.add<Suction>(e, Suction{b2_nullJointId, 0.0f, 0.0f, 0});
        } else if (node.type == PartType::Tape) {
            w.add<Tape>(e, Tape{0});
        }
        bodies.parts[i] = e;
    }
}

ecs::Entity spawnRig(ecs::World& w, const Blueprint& blueprint, u8 player, Vec2 at, f32 groundY) {
    const Tuning& t = ecs::getSingleton<ActiveTuning>(w).value;
    const b2WorldId world = ecs::getSingleton<physics::PhysicsWorld>(w).id;
    const u64 tick = ecs::getSingleton<ArenaState>(w).tick;

    const ecs::Entity core = w.spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = physics::toB2(Vec2{at.x, groundY + kSpawnLift});
    bd.angularDamping = kAngularDamping;
    bd.userData = physics::toUserData(core);
    const b2BodyId body = b2CreateBody(world, &bd);
    const b2ShapeDef def = makeShapeDef(t.core.density, t.core.friction, getRigGroup(player));
    const b2Circle circle{b2Vec2{0.0f, 0.0f}, t.core.radius};
    b2CreateCircleShape(body, &def, &circle);

    w.add<Rig>(core, Rig{0.0f, 0.0f, 0.0f, 0.0f, 0, player, 0, 0, 0, kNoPlayer, 0});
    w.add<RigDesign>(core, RigDesign{blueprint});
    w.add<input::PlayerInput>(core, input::PlayerInput{player, {}, {}});
    w.add<RigPart>(core, RigPart{core, ecs::Entity{}, kCoreParent, PartType::Count, 0, 0});
    w.add<RigidBody>(core, RigidBody{body});
    w.add<Pose>(core, physics::readPose(body));
    w.add<PartStress>(core, PartStress{0.0f, 0.0f, 1.0f, tick});

    spawnRigNodes(w, core, 0);

    // Lower the rig so its lowest point rests just above the ground.
    f32 minY = 1e30f;
    w.query<RigPart, RigidBody>().each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        if (p.owner == core) {
            minY = std::min(minY, b2Body_ComputeBounds(rb.id).lowerBound.y);
        }
    });
    const f32 dy = groundY + kGroundClearance - minY;
    w.query<RigPart, RigidBody, Pose>().each(
        [&](ecs::Entity, const RigPart& p, const RigidBody& rb, Pose& pose) {
            if (p.owner == core) {
                const b2WorldTransform xf = b2Body_GetTransform(rb.id);
                b2Body_SetTransform(rb.id, b2Vec2{xf.p.x, xf.p.y + dy}, xf.q);
                pose = physics::readPose(rb.id);
            }
        });
    recomputeRigMass(w, core);
    return core;
}

void recomputeRigMass(ecs::World& w, ecs::Entity rig) {
    const Tuning& t = ecs::getSingleton<ActiveTuning>(w).value;
    const Blueprint& bp = w.get<RigDesign>(rig)->blueprint;
    std::array<f32, kMaxParts> subtree{};
    f32 total = 0.0f;
    w.query<RigPart, RigidBody>().each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        if (p.owner != rig) {
            return;
        }
        const f32 m = b2Body_GetMass(rb.id);
        total += m;
        if (p.node != kCoreParent) {
            subtree[static_cast<u32>(p.node)] = m;
        }
    });
    // Children follow their parents, so a reverse pass sums every subtree.
    for (u32 i = bp.count; i-- > 0;) {
        if (bp.nodes[i].parent != kCoreParent) {
            subtree[static_cast<u32>(bp.nodes[i].parent)] += subtree[i];
        }
    }
    w.get<Rig>(rig)->totalMass = total;
    w.query<RigPart, PartStress>().each([&](ecs::Entity, const RigPart& p, PartStress& s) {
        if (p.owner == rig && p.node != kCoreParent) {
            const f32 sub = subtree[static_cast<u32>(p.node)];
            s.breakMass = std::max({sub, total - sub, t.minRestMass});
        }
    });
}

void destroyAssembly(ecs::World& w, ecs::Entity owner) {
    std::array<ecs::Entity, kMaxParts + 1> bodies{};
    u32 n = 0;
    w.query<RigPart>().each([&](ecs::Entity e, const RigPart& p) {
        if (p.owner == owner && n < bodies.size()) {
            bodies[n++] = e;
        }
    });
    bool hasOwnerBody = false;
    for (u32 i = 0; i < n; ++i) {
        hasOwnerBody = hasOwnerBody || bodies[i] == owner;
        physics::destroyBodyEntity(w, bodies[i]);
    }
    if (!hasOwnerBody && w.isAlive(owner)) {
        w.destroy(owner);
    }
}

} // namespace nuts_bolts::game
