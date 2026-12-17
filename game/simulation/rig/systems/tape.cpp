#include "rig/rig_systems.hpp"

#include <algorithm>
#include <array>

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

constexpr u32 kMaxTapedPieces = 32; // pieces stuck to tape rolls across the arena

void setAssemblyGroup(ecs::World& w, ecs::Entity owner, i32 group) {
    w.query<RigPart, RigidBody>().each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        if (p.owner == owner) {
            setGroup(rb.id, group);
        }
    });
}

} // namespace

void updateTapeSystem(ecs::World& w, const ecs::TickContext&) {
    const PartStats& s = getPartStats(getActiveTuning(w), PartType::Tape);
    const b2WorldId world = ecs::getSingleton<physics::PhysicsWorld>(w).id;
    w.query<Tape>().each([](ecs::Entity, Tape& tape) { tape.count = 0; });
    // Pieces whose weld, roll or rig is gone drop off and collide with their old rig again.
    std::array<ecs::Entity, kMaxTapedPieces> dropped{};
    u32 droppedCount = 0;
    w.query<TapedTo, RigPart>().each([&](ecs::Entity e, const TapedTo& taped, const RigPart&) {
        Tape* tape = w.isAlive(taped.tape) ? w.get<Tape>(taped.tape) : nullptr;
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
    struct CaughtPiece {
        ecs::Entity tape;
        ecs::Entity piece;
        b2JointId joint;
    };
    std::array<CaughtPiece, kMaxTapedPieces> caught{};
    u32 caughtCount = 0;
    const u8 slots = static_cast<u8>(std::max(0.0f, s.slots));
    w.query<Tape, RigPart, RigidBody>().each(
        [&](ecs::Entity e, Tape& tape, const RigPart& p, const RigidBody& rb) {
            const Rig* rig = w.get<Rig>(p.owner);
            if (rig == nullptr) {
                return;
            }
            forEachTouching(rb.id, [&](b2ShapeId other, Vec2 contact, const b2Manifold&) {
                const ecs::Entity piece = physics::getBodyEntity(b2Shape_GetBody(other));
                if (tape.count >= slots || caughtCount == caught.size() || !w.isAlive(piece) ||
                    !w.has<Debris>(piece) || w.has<TapedTo>(piece)) {
                    return;
                }
                for (u32 i = 0; i < caughtCount; ++i) {
                    if (caught[i].piece == piece) {
                        return; // two rolls touched it this tick
                    }
                }
                const b2JointId joint = createWeldAt(world, rb.id, b2Shape_GetBody(other), contact);
                caught[caughtCount++] = CaughtPiece{e, piece, joint};
                ++tape.count;
                // The piece joins the rig's collision group so it does not grind against the rig.
                setAssemblyGroup(w, w.get<RigPart>(piece)->owner, getRigGroup(rig->player));
                pushRigEvent(w, GameEventType::Grab, rig->player, contact, static_cast<u8>(PartType::Tape));
            });
        });
    for (u32 i = 0; i < caughtCount; ++i) {
        w.add<TapedTo>(caught[i].piece, TapedTo{caught[i].tape, caught[i].joint});
    }
}

} // namespace nuts_bolts::game
