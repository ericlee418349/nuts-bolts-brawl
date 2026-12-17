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

constexpr f32 SPAWN_LIFT = 5.0f;
constexpr f32 GROUND_CLEARANCE = 0.12f;
constexpr f32 RESTITUTION = 0.05f;
constexpr f32 ANGULAR_DAMPING = 0.05f;
constexpr int MAX_SHAPES_PER_BODY = 8;

b2ShapeDef MakeShapeDef(f32 density, f32 friction, i32 group) {
    b2ShapeDef def = b2DefaultShapeDef();
    def.density = density;
    def.material.friction = friction;
    def.material.restitution = RESTITUTION;
    def.filter.groupIndex = group;
    def.enableHitEvents = true;
    return def;
}

void AddPartShapes(b2BodyId body, PartType type, const PartStats& stats, i32 group) {
    const PartGeometry& g = GetPartGeometry(type);
    const b2ShapeDef def = MakeShapeDef(stats.density, stats.friction, group);
    for (u32 i = 0; i < g.shapeCount; ++i) {
        const PartShape& s = g.shapes[i];
        if (s.isCircle) {
            const b2Circle c{physics::ToB2(s.center), s.halfWidth};
            b2CreateCircleShape(body, &def, &c);
        } else {
            const b2Polygon p =
                b2MakeOffsetBox(s.halfWidth, s.halfHeight, physics::ToB2(s.center), b2Rot_identity);
            b2CreatePolygonShape(body, &def, &p);
        }
    }
}

// Spec 1.5: a child may weigh at most massRatioLimit times its parent, which keeps long
// chains from exploding in the solver. Heavier parts are made less dense.
void ClampMassRatio(b2BodyId body, b2BodyId parent, f32 limit) {
    const f32 maxMass = limit * b2Body_GetMass(parent);
    const f32 mass = b2Body_GetMass(body);
    if (mass <= maxMass) {
        return;
    }
    const f32 k = maxMass / mass;
    std::array<b2ShapeId, MAX_SHAPES_PER_BODY> shapes{};
    const int n = b2Body_GetShapes(body, shapes.data(), MAX_SHAPES_PER_BODY);
    for (int i = 0; i < n; ++i) {
        b2Shape_SetDensity(shapes[static_cast<u32>(i)], b2Shape_GetDensity(shapes[static_cast<u32>(i)]) * k,
                           false);
    }
    b2Body_UpdateMassFromShapes(body);
}

Vec2 RotateVec(Vec2 v, f32 angle) {
    const b2Rot q = b2MakeRot(angle);
    return Vec2{q.c * v.x - q.s * v.y, q.s * v.x + q.c * v.y};
}

Socket GetLocalSocket(const Tuning& t, const RigPart& part, u32 socket) {
    return part.node == CORE_PARENT ? GetCoreSocket(t.core.radius, socket)
                                    : GetPartGeometry(part.type).sockets[socket];
}

b2JointId CreateJoint(b2WorldId world, JointType type, const PartStats& stats, b2BodyId parent,
                      b2BodyId child, Vec2 parentLocalAnchor, f32 socketAngle, Vec2 childLocalAnchor,
                      ecs::Entity owner) {
    b2JointDef base{};
    base.bodyIdA = parent;
    base.bodyIdB = child;
    base.localFrameA = b2Transform{physics::ToB2(parentLocalAnchor), b2MakeRot(socketAngle)};
    base.localFrameB = b2Transform{physics::ToB2(childLocalAnchor), b2Rot_identity};
    base.userData = physics::ToUserData(owner);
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
    std::array<ecs::Entity, MAX_PARTS> parts{};
};

NodeBodies CollectBodies(ecs::World& w, ecs::Entity owner) {
    NodeBodies out;
    w.Query<RigPart>().Each([&](ecs::Entity e, const RigPart& p) {
        if (p.owner != owner) {
            return;
        }
        if (p.node == CORE_PARENT) {
            out.core = e;
        } else {
            out.parts[static_cast<u32>(p.node)] = e;
        }
    });
    return out;
}

} // namespace

SocketPose GetSocketPose(ecs::World& w, ecs::Entity body, u32 socket) {
    const Tuning& t = ecs::GetSingleton<ActiveTuning>(w).value;
    const RigPart& part = *w.Get<RigPart>(body);
    const Pose pose = physics::ReadPose(w.Get<RigidBody>(body)->id);
    const Socket s = GetLocalSocket(t, part, socket);
    return SocketPose{pose.position + RotateVec(s.position, pose.angle), pose.angle + s.angle};
}

void SpawnRigNodes(ecs::World& w, ecs::Entity rig, i32 firstNode) {
    const Tuning& t = ecs::GetSingleton<ActiveTuning>(w).value;
    const b2WorldId world = ecs::GetSingleton<physics::PhysicsWorld>(w).id;
    const u64 tick = ecs::GetSingleton<ArenaState>(w).tick;
    const Rig& rigState = *w.Get<Rig>(rig);
    const u8 player = rigState.player;
    const Blueprint bp = w.Get<RigDesign>(rig)->blueprint;
    NodeBodies bodies = CollectBodies(w, rig);
    for (u32 i = static_cast<u32>(firstNode); i < bp.count; ++i) {
        const PartNode& node = bp.nodes[i];
        const ecs::Entity parentEntity =
            node.parent == CORE_PARENT ? bodies.core : bodies.parts[static_cast<u32>(node.parent)];
        NUTS_BOLTS_ASSERT(!parentEntity.IsNull(), "parent body must exist before its child");
        const b2BodyId parentBody = w.Get<RigidBody>(parentEntity)->id;
        const SocketPose sp = GetSocketPose(w, parentEntity, node.socket);
        const PartGeometry& g = GetPartGeometry(node.type);
        const PartStats& stats = GetPartStats(t, node.type);
        const Vec2 dir{std::cos(sp.angle), std::sin(sp.angle)};
        const Vec2 origin = sp.position + dir * g.offset;

        const ecs::Entity e = w.Spawn();
        b2BodyDef bd = b2DefaultBodyDef();
        bd.type = b2_dynamicBody;
        bd.position = physics::ToB2(origin);
        bd.rotation = b2MakeRot(sp.angle);
        bd.angularDamping = ANGULAR_DAMPING;
        bd.linearVelocity = b2Body_GetWorldPointVelocity(parentBody, physics::ToB2(origin));
        bd.angularVelocity = b2Body_GetAngularVelocity(parentBody);
        bd.userData = physics::ToUserData(e);
        const b2BodyId body = b2CreateBody(world, &bd);
        AddPartShapes(body, node.type, stats, GetRigGroup(player));
        ClampMassRatio(body, parentBody, t.massRatioLimit);

        // Revolute parts pivot at their own origin; prismatic and welded parts at the socket.
        const RigPart& parentPart = *w.Get<RigPart>(parentEntity);
        const Socket local = GetLocalSocket(t, parentPart, node.socket);
        const bool isPivotAtOrigin = g.joint == JointType::Revolute;
        const Vec2 parentAnchor =
            isPivotAtOrigin ? local.position + Vec2{std::cos(local.angle), std::sin(local.angle)} * g.offset
                            : local.position;
        const Vec2 childAnchor = isPivotAtOrigin ? Vec2{} : Vec2{-g.offset, 0.0f};
        const b2JointId joint =
            CreateJoint(world, g.joint, stats, parentBody, body, parentAnchor, local.angle, childAnchor, e);

        w.Add<RigPart>(e, RigPart{rig, parentEntity, static_cast<i8>(i), node.type, 0, 0});
        w.Add<RigidBody>(e, RigidBody{body});
        w.Add<Pose>(e, physics::ReadPose(body));
        w.Add<PartJoint>(e, PartJoint{joint});
        w.Add<PartStress>(e, PartStress{0.0f, 0.0f, 1.0f, tick});
        if (g.drive == DriveType::Thrust || g.drive == DriveType::Buoyant) {
            w.Add<Thruster>(e, Thruster{stats.fuel, 0});
        } else if (g.drive == DriveType::Grab) {
            w.Add<Grip>(e, Grip{b2_nullJointId, 0.0f, 0});
        } else if (g.drive == DriveType::Punch) {
            w.Add<Punch>(e, Punch{-stats.punchTime, 1});
        } else if (g.drive == DriveType::Honk) {
            w.Add<Horn>(e, Horn{0.0f, 0});
        } else if (g.drive == DriveType::Magnet) {
            w.Add<Magnet>(e, Magnet{0});
        } else if (g.drive == DriveType::Suction) {
            w.Add<Suction>(e, Suction{b2_nullJointId, 0.0f, 0.0f, 0});
        } else if (node.type == PartType::Tape) {
            w.Add<Tape>(e, Tape{0});
        }
        bodies.parts[i] = e;
    }
}

ecs::Entity SpawnRig(ecs::World& w, const Blueprint& blueprint, u8 player, Vec2 at, f32 groundY) {
    const Tuning& t = ecs::GetSingleton<ActiveTuning>(w).value;
    const b2WorldId world = ecs::GetSingleton<physics::PhysicsWorld>(w).id;
    const u64 tick = ecs::GetSingleton<ArenaState>(w).tick;

    const ecs::Entity core = w.Spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = physics::ToB2(Vec2{at.x, groundY + SPAWN_LIFT});
    bd.angularDamping = ANGULAR_DAMPING;
    bd.userData = physics::ToUserData(core);
    const b2BodyId body = b2CreateBody(world, &bd);
    const b2ShapeDef def = MakeShapeDef(t.core.density, t.core.friction, GetRigGroup(player));
    const b2Circle circle{b2Vec2{0.0f, 0.0f}, t.core.radius};
    b2CreateCircleShape(body, &def, &circle);

    w.Add<Rig>(core, Rig{0.0f, 0.0f, 0.0f, 0.0f, 0, player, 0, 0, 0, NO_PLAYER, 0});
    w.Add<RigDesign>(core, RigDesign{blueprint});
    w.Add<input::PlayerInput>(core, input::PlayerInput{player, {}, {}});
    w.Add<RigPart>(core, RigPart{core, ecs::Entity{}, CORE_PARENT, PartType::Count, 0, 0});
    w.Add<RigidBody>(core, RigidBody{body});
    w.Add<Pose>(core, physics::ReadPose(body));
    w.Add<PartStress>(core, PartStress{0.0f, 0.0f, 1.0f, tick});

    SpawnRigNodes(w, core, 0);

    // Lower the rig so its lowest point rests just above the ground.
    f32 minY = 1e30f;
    w.Query<RigPart, RigidBody>().Each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        if (p.owner == core) {
            minY = std::min(minY, b2Body_ComputeBounds(rb.id).lowerBound.y);
        }
    });
    const f32 dy = groundY + GROUND_CLEARANCE - minY;
    w.Query<RigPart, RigidBody, Pose>().Each(
        [&](ecs::Entity, const RigPart& p, const RigidBody& rb, Pose& pose) {
            if (p.owner == core) {
                const b2WorldTransform xf = b2Body_GetTransform(rb.id);
                b2Body_SetTransform(rb.id, b2Vec2{xf.p.x, xf.p.y + dy}, xf.q);
                pose = physics::ReadPose(rb.id);
            }
        });
    RecomputeRigMass(w, core);
    return core;
}

void RecomputeRigMass(ecs::World& w, ecs::Entity rig) {
    const Tuning& t = ecs::GetSingleton<ActiveTuning>(w).value;
    const Blueprint& bp = w.Get<RigDesign>(rig)->blueprint;
    std::array<f32, MAX_PARTS> subtree{};
    f32 total = 0.0f;
    w.Query<RigPart, RigidBody>().Each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        if (p.owner != rig) {
            return;
        }
        const f32 m = b2Body_GetMass(rb.id);
        total += m;
        if (p.node != CORE_PARENT) {
            subtree[static_cast<u32>(p.node)] = m;
        }
    });
    // Children follow their parents, so a reverse pass sums every subtree.
    for (u32 i = bp.count; i-- > 0;) {
        if (bp.nodes[i].parent != CORE_PARENT) {
            subtree[static_cast<u32>(bp.nodes[i].parent)] += subtree[i];
        }
    }
    w.Get<Rig>(rig)->totalMass = total;
    w.Query<RigPart, PartStress>().Each([&](ecs::Entity, const RigPart& p, PartStress& s) {
        if (p.owner == rig && p.node != CORE_PARENT) {
            const f32 sub = subtree[static_cast<u32>(p.node)];
            s.breakMass = std::max({sub, total - sub, t.minRestMass});
        }
    });
}

void DestroyAssembly(ecs::World& w, ecs::Entity owner) {
    std::array<ecs::Entity, MAX_PARTS + 1> bodies{};
    u32 n = 0;
    w.Query<RigPart>().Each([&](ecs::Entity e, const RigPart& p) {
        if (p.owner == owner && n < bodies.size()) {
            bodies[n++] = e;
        }
    });
    bool hasOwnerBody = false;
    for (u32 i = 0; i < n; ++i) {
        hasOwnerBody = hasOwnerBody || bodies[i] == owner;
        physics::DestroyBodyEntity(w, bodies[i]);
    }
    if (!hasOwnerBody && w.IsAlive(owner)) {
        w.Destroy(owner);
    }
}

} // namespace nuts_bolts::game
