#include "Rig/RigSystems.hpp"

#include <algorithm>
#include <array>

#include "Ecs/EventWorld.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigComponents.hpp"
#include "Rig/RigEvents.hpp"
#include "Rig/RigUtil.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

constexpr u32 MAX_TAPED_PIECES = 32; // pieces stuck to tape rolls across the arena

void SetAssemblyGroup(ecs::World& w, ecs::Entity owner, i32 group) {
    w.Query<RigPart, RigidBody>().Each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        if (p.owner == owner) {
            SetGroup(rb.id, group);
        }
    });
}

} // namespace

void UpdateTapeSystem(ecs::World& w, const ecs::TickContext&) {
    const PartStats& s = GetPartStats(GetActiveTuning(w), PartType::Tape);
    const b2WorldId world = ecs::GetSingleton<physics::PhysicsWorld>(w).id;
    w.Query<Tape>().Each([](ecs::Entity, Tape& tape) { tape.count = 0; });
    // Pieces whose weld, roll or rig is gone drop off and collide with their old rig again.
    std::array<ecs::Entity, MAX_TAPED_PIECES> dropped{};
    u32 droppedCount = 0;
    w.Query<TapedTo, RigPart>().Each([&](ecs::Entity e, const TapedTo& taped, const RigPart&) {
        Tape* tape = w.IsAlive(taped.tape) ? w.Get<Tape>(taped.tape) : nullptr;
        const RigPart* roll = tape != nullptr ? w.Get<RigPart>(taped.tape) : nullptr;
        if (tape != nullptr && roll != nullptr && w.Has<Rig>(roll->owner) && b2Joint_IsValid(taped.joint)) {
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
        const ecs::Entity cluster = w.Get<RigPart>(dropped[i])->owner;
        if (const DebrisCluster* dc = w.Get<DebrisCluster>(cluster)) {
            SetAssemblyGroup(w, cluster, dc->group);
        }
        w.Remove<TapedTo>(dropped[i]);
    }
    struct CaughtPiece {
        ecs::Entity tape;
        ecs::Entity piece;
        b2JointId joint;
    };
    std::array<CaughtPiece, MAX_TAPED_PIECES> caught{};
    u32 caughtCount = 0;
    const u8 slots = static_cast<u8>(std::max(0.0f, s.slots));
    w.Query<Tape, RigPart, RigidBody>().Each(
        [&](ecs::Entity e, Tape& tape, const RigPart& p, const RigidBody& rb) {
            const Rig* rig = w.Get<Rig>(p.owner);
            if (rig == nullptr) {
                return;
            }
            ForEachTouching(rb.id, [&](b2ShapeId other, Vec2 contact, const b2Manifold&) {
                const ecs::Entity piece = physics::GetBodyEntity(b2Shape_GetBody(other));
                if (tape.count >= slots || caughtCount == caught.size() || !w.IsAlive(piece) ||
                    !w.Has<Debris>(piece) || w.Has<TapedTo>(piece)) {
                    return;
                }
                for (u32 i = 0; i < caughtCount; ++i) {
                    if (caught[i].piece == piece) {
                        return; // two rolls touched it this tick
                    }
                }
                const b2JointId joint = CreateWeldAt(world, rb.id, b2Shape_GetBody(other), contact);
                caught[caughtCount++] = CaughtPiece{e, piece, joint};
                ++tape.count;
                // The piece joins the rig's collision group so it does not grind against the rig.
                SetAssemblyGroup(w, w.Get<RigPart>(piece)->owner, GetRigGroup(rig->player));
                ecs::SendEvent(w, GrabEvent{rig->player, PartType::Tape, contact});
            });
        });
    for (u32 i = 0; i < caughtCount; ++i) {
        w.Add<TapedTo>(caught[i].piece, TapedTo{caught[i].tape, caught[i].joint});
    }
}

} // namespace nuts_bolts::game
