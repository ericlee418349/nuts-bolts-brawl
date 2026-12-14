#pragma once

#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/entity.hpp"
#include "ecs/scheduler.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

struct GameEvent;

// Adds an event to this tick's GameEvents; dropped when the reserved buffer is full, so a
// busy tick never allocates.
void pushGameEvent(ecs::World& w, const GameEvent& e);

struct Rig;
// Reports a hard hit on victim by attacker at a world point (GameEventType::Hit), for the view's
// impact stars. A repeat by the same attacker within kHitRepeatTicks of its last counted hit is
// dropped, and so is any hit once the buffer is half full, so hits never crowd out the events
// the rules read. Call it before recording the hit in victim.lastHitBy / lastHitTick.
inline constexpr u64 kHitRepeatTicks = 12; // 0.2 s at 60 Hz
void reportHit(ecs::World& w, const Rig& victim, u8 attacker, u8 part, Vec2 at, u64 tick);

// Rig systems, by phase (docs/coding-standards.md 3.2). Each is a free function over
// components; cross-tick state lives in Rig, PartStress, Thruster, Grip and singletons.

// Input: clears GameEvents and advances ArenaState::tick.
void beginTickSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim: Rig::grounded from the bodies' current contacts.
void rigGroundSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim: the guaranteed movement (spec 1.7): push left/right, jump with cooldown, and turn
// a badly tilted rig upright while jumping.
void rigMoveSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim: the 4-key macro: every part's bindings and its owner's held action keys set its
// motor target (servo, spin, piston), thrust or grip toggle.
void partDriveSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim, after partDrive: every horn that went off this tick shoves the other rigs within
// its reach away from it (one blast per rig, weaker towards the edge, with a little lift).
void hornBlastSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim, after hornBlast: every magnet whose key is held pulls the bodies of other rigs and
// loose pieces within its reach towards it, and is pulled back as hard.
void magnetPullSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim: scaled contact impulses into PartStress::hitImpulse (hits from static bodies
// and from the rig's own parts do not count, so landing never breaks anything).
void hitAccumulateSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim: closed claws weld to what they touch; welds torn too hard let go.
void gripSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim, after grip: a suction foot whose key is held welds to the level surface it
// touches, and lets go when the key is released, after holdTime, or when torn off.
void suctionSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim, after suction: tape rolls weld loose pieces that touch them (up to slots each);
// pieces whose roll broke off or whose weld is gone drop off again.
void tapeSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim: joint and hit stress; the most stressed part of each rig past 1 breaks off.
void breakSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim: holding pick near debris for scavengeHoldSeconds attaches it.
void pickupSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim: caps body speeds, removes debris that left the world, flags rigs that did.
void cleanupSystem(ecs::World& w, const ecs::TickContext& ctx);

// Adds every rig system plus the input and physics systems, in order.
void addRigSystems(ecs::Scheduler& s);

// Breaks part (and its subtree) off its rig into a new debris cluster. Returns the cluster.
ecs::Entity detachPart(ecs::World& w, ecs::Entity part);
// Attaches a debris cluster to the rig at the free socket nearest to it. Fails (returning
// false, cluster untouched) if the rig is full or has no free socket.
bool attachCluster(ecs::World& w, ecs::Entity rig, ecs::Entity cluster);

} // namespace nuts_bolts::game
