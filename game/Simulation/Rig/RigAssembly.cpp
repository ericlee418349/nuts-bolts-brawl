#include "Rig/RigAssembly.hpp"

#include <algorithm>
#include <array>

#include "Core/Assert.hpp"
#include "Ecs/EventWorld.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigComponents.hpp"
#include "Rig/RigEvents.hpp"
#include "Rig/RigSpawn.hpp"
#include "Rig/RigUtil.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

constexpr i32 DEBRIS_GROUP_BASE = 100;
constexpr i32 DEBRIS_GROUP_SPAN = 20000;

void DisableMotor(b2JointId joint) {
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

ecs::Entity DetachPart(ecs::World& w, ecs::Entity part) {
    const Tuning& t = GetActiveTuning(w);
    ArenaState& arena = ecs::GetSingleton<ArenaState>(w);
    const RigPart start = *w.Get<RigPart>(part);
    NUTS_BOLTS_ASSERT(start.node != CORE_PARENT, "the core cannot break off");
    const ecs::Entity rig = start.owner;
    const u8 player = w.Get<Rig>(rig)->player;
    if (const PartJoint* j = w.Get<PartJoint>(part); j != nullptr && b2Joint_IsValid(j->id)) {
        b2DestroyJoint(j->id);
    }
    w.Get<PartJoint>(part)->id = b2_nullJointId;

    Blueprint& design = w.Get<RigDesign>(rig)->blueprint;
    const u32 oldCount = design.count;
    Blueprint sub;
    NodeRemap remap{};
    RemoveSubtree(design, start.node, &sub, &remap);
    NodeRemap toSub{};
    i8 next = 0;
    for (u32 i = 0; i < oldCount; ++i) {
        toSub[i] = remap[i] == NO_NODE ? next++ : static_cast<i8>(NO_NODE);
    }

    const i32 group =
        -(DEBRIS_GROUP_BASE + static_cast<i32>(arena.nextClusterId++ % static_cast<u32>(DEBRIS_GROUP_SPAN)));
    const u64 bornTick = arena.tick;
    // No component reference is held past this point: spawn and add are structural changes.
    const ecs::Entity cluster = w.Spawn();

    std::array<ecs::Entity, MAX_PARTS> moved{};
    u32 movedCount = 0;
    w.Query<RigPart, RigidBody>().Each([&](ecs::Entity e, RigPart& p, const RigidBody& rb) {
        if (p.owner != rig || p.node == CORE_PARENT) {
            return;
        }
        const u32 old = static_cast<u32>(p.node);
        if (remap[old] != NO_NODE) {
            p.node = remap[old];
            return;
        }
        p.owner = cluster;
        p.node = toSub[old];
        p.isActive = 0;
        if (e == part) {
            p.parent = ecs::Entity{};
        }
        SetGroup(rb.id, group);
        moved[movedCount++] = e;
    });
    for (u32 i = 0; i < movedCount; ++i) {
        const ecs::Entity e = moved[i];
        if (const PartJoint* j = w.Get<PartJoint>(e)) {
            DisableMotor(j->id);
        }
        if (Grip* g = w.Get<Grip>(e)) {
            ReleaseGrip(*g);
            g->isClosed = 0;
        }
        w.Get<PartStress>(e)->stress = 0.0f;
        w.Add<Debris>(e);
    }
    w.Add<DebrisCluster>(cluster, DebrisCluster{sub, part, bornTick, group, player});

    RecomputeRigMass(w, rig);
    ++w.Get<Rig>(rig)->breakCount;
    ecs::SendEvent(w, BreakEvent{player, w.Get<RigPart>(part)->type, w.Get<Pose>(part)->position});

    // Keep the number of clusters bounded so Box2D's own allocations stay bounded (spec 3.7).
    u32 clusters = 0;
    ecs::Entity oldest;
    u64 oldestTick = ~u64{0};
    w.Query<DebrisCluster>().Each([&](ecs::Entity e, const DebrisCluster& dc) {
        ++clusters;
        if (dc.bornTick < oldestTick) {
            oldestTick = dc.bornTick;
            oldest = e;
        }
    });
    if (clusters > static_cast<u32>(t.maxDebrisClusters) && oldest != cluster) {
        DestroyAssembly(w, oldest);
    }
    return cluster;
}

bool AttachCluster(ecs::World& w, ecs::Entity rig, ecs::Entity cluster) {
    const Tuning& t = GetActiveTuning(w);
    Blueprint& design = w.Get<RigDesign>(rig)->blueprint;
    const DebrisCluster dc = *w.Get<DebrisCluster>(cluster);
    if (static_cast<u32>(design.count) + dc.blueprint.count >
        std::min(MAX_PARTS, static_cast<u32>(t.maxParts))) {
        return false;
    }
    const Vec2 target = w.Get<Pose>(dc.root)->position;
    i32 bestParent = NO_NODE;
    u32 bestSocket = 0;
    f32 bestD = 1e30f;
    bool isFound = false;
    std::array<ecs::Entity, MAX_PARTS + 1> bodies{};
    u32 n = 0;
    w.Query<RigPart>().Each([&](ecs::Entity e, const RigPart& p) {
        if (p.owner == rig) {
            bodies[n++] = e;
        }
    });
    for (u32 b = 0; b < n; ++b) {
        const i32 node = w.Get<RigPart>(bodies[b])->node;
        const u32 sockets = GetSocketCount(design, node);
        for (u32 s = 0; s < sockets; ++s) {
            if (FindChildAt(design, node, s) != NO_NODE) {
                continue;
            }
            const Vec2 d = GetSocketPose(w, bodies[b], s).position - target;
            if (LengthSq(d) < bestD) {
                bestD = LengthSq(d);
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
    const u8 picker = w.Get<Rig>(rig)->player;
    if (dc.formerOwner != picker) {
        MarkPartsFree(piece); // scavenged: someone else paid for it. Your own parts back cost as before.
    }
    if (IsActuated(piece.nodes[0].type) && !HasBinding(piece.nodes[0])) {
        piece.nodes[0].bind[FindLeastUsedKey(design)] = 1;
    }
    i32 root = NO_NODE;
    if (GraftSubtree(design, bestParent, bestSocket, piece, &root) != EditResult::Ok) {
        return false;
    }
    DestroyAssembly(w, cluster);
    SpawnRigNodes(w, rig, root);
    RecomputeRigMass(w, rig);
    ecs::SendEvent(w, AttachEvent{picker, target});
    return true;
}

} // namespace nuts_bolts::game
