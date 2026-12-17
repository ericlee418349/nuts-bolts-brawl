#pragma once

#include "ecs/scheduler.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Rig systems, by phase (docs/coding-standards.md 3.2). Each is a free function over
// components in rig/systems/; cross-tick state lives in Rig, PartStress, Thruster, Grip and
// singletons. arena/simulation_startup.cpp gives them their order.

// Input: clears GameEvents and advances ArenaState::tick.
void beginTickSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim: Rig::grounded from the bodies' current contacts.
void updateRigGroundedSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim: the guaranteed movement (spec 1.7): push left/right, jump with cooldown, and turn
// a badly tilted rig upright while jumping.
void moveRigSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim: the 4-key macro: every part's bindings and its owner's held action keys set its
// motor target (servo, spin, piston), thrust or grip toggle.
void drivePartSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim, after partDrive: every horn that went off this tick shoves the other rigs within
// its reach away from it (one blast per rig, weaker towards the edge, with a little lift).
void applyHornBlastSystem(ecs::World& w, const ecs::TickContext& ctx);
// PreSim, after hornBlast: every magnet whose key is held pulls the bodies of other rigs and
// loose pieces within its reach towards it, and is pulled back as hard.
void applyMagnetPullSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim: scaled contact impulses into PartStress::hitImpulse (hits from static bodies
// and from the rig's own parts do not count, so landing never breaks anything).
void accumulateHitSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim: closed claws weld to what they touch; welds torn too hard let go.
void updateGripSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim, after grip: a suction foot whose key is held welds to the level surface it
// touches, and lets go when the key is released, after holdTime, or when torn off.
void updateSuctionSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim, after suction: tape rolls weld loose pieces that touch them (up to slots each);
// pieces whose roll broke off or whose weld is gone drop off again.
void updateTapeSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim: joint and hit stress; the most stressed part of each rig past 1 breaks off.
void breakPartSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim: holding pick near debris for scavengeHoldSeconds attaches it.
void attachDebrisSystem(ecs::World& w, const ecs::TickContext& ctx);
// PostSim: caps body speeds, removes debris that left the world, flags rigs that did.
void enforceBodyLimitsSystem(ecs::World& w, const ecs::TickContext& ctx);

} // namespace nuts_bolts::game
