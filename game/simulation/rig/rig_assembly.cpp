#include "rig/rig_assembly.hpp"

#include <algorithm>
#include <array>

#include "core/assert.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_spawn.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

constexpr i32 kDebrisGroupBase = 100;
constexpr i32 kDebrisGroupSpan = 20000;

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

} // namespace

ecs::Entity detachPart(ecs::World& w, ecs::Entity part) {
    const Tuning& t = getActiveTuning(w);
    ArenaState& arena = ecs::getSingleton<ArenaState>(w);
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
        p.isActive = 0;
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
            g->isClosed = 0;
        }
        w.get<PartStress>(e)->stress = 0.0f;
        w.add<Debris>(e);
    }
    w.add<DebrisCluster>(cluster, DebrisCluster{sub, part, bornTick, group, player});

    recomputeRigMass(w, rig);
    ++w.get<Rig>(rig)->breakCount;
    pushRigEvent(w, GameEventType::Break, player, w.get<Pose>(part)->position,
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
    const Tuning& t = getActiveTuning(w);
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
    bool isFound = false;
    std::array<ecs::Entity, kMaxParts + 1> bodies{};
    u32 n = 0;
    w.query<RigPart>().each([&](ecs::Entity e, const RigPart& p) {
        if (p.owner == rig) {
            bodies[n++] = e;
        }
    });
    for (u32 b = 0; b < n; ++b) {
        const i32 node = w.get<RigPart>(bodies[b])->node;
        const u32 sockets = getSocketCount(design, node);
        for (u32 s = 0; s < sockets; ++s) {
            if (findChildAt(design, node, s) != kNoNode) {
                continue;
            }
            const Vec2 d = getSocketPose(w, bodies[b], s).position - target;
            if (lengthSq(d) < bestD) {
                bestD = lengthSq(d);
                bestParent = node;
                bestSocket = s;
                isFound = true;
            }
        }
    }
    if (!isFound) {
        return false;
    }
    Blueprint piece = dc.blueprint;
    const u8 picker = w.get<Rig>(rig)->player;
    if (dc.formerOwner != picker) {
        markPartsFree(piece); // scavenged: someone else paid for it. Your own parts back cost as before.
    }
    if (isActuated(piece.nodes[0].type) && !hasBinding(piece.nodes[0])) {
        piece.nodes[0].bind[findLeastUsedKey(design)] = 1;
    }
    i32 root = kNoNode;
    if (graftSubtree(design, bestParent, bestSocket, piece, &root) != EditResult::Ok) {
        return false;
    }
    destroyAssembly(w, cluster);
    spawnRigNodes(w, rig, root);
    recomputeRigMass(w, rig);
    pushRigEvent(w, GameEventType::Attach, picker, target);
    return true;
}

} // namespace nuts_bolts::game
