#pragma once

#include "Core/Math.hpp"
#include "Core/Types.hpp"
#include "Parts/PartCatalog.hpp"
#include "Rig/RigComponents.hpp"

namespace nuts_bolts::game {

// What the rig systems report each tick, for the view, the sound and the awards. No system reads
// them back. Sent with ecs::SendEvent; player is always the rig it happened to.

struct JumpEvent {
    u8 player;
    Vec2 position;
};

// A press set off a part that fires: a piston, a glove or a horn.
struct PartFiredEvent {
    u8 player;
    PartType part;
    Vec2 position;
};

// A claw, a suction cup or a roll of tape caught something.
struct GrabEvent {
    u8 player;
    PartType part;
    Vec2 position;
};

// A part came off.
struct BreakEvent {
    u8 player;
    PartType part;
    Vec2 position;
};

// A loose piece was picked up and joined the rig.
struct AttachEvent {
    u8 player;
    Vec2 position;
};

// A rival hit this rig hard.
struct RigHitEvent {
    u8 player;
    u8 attacker;
    HitWeapon weapon;
    Vec2 position;
};

void RegisterRigEvents(ecs::World& events);

// Sends a RigHitEvent for a hard hit on victim by attacker at a world point. A repeat by the same
// attacker within HIT_REPEAT_TICKS of its last counted hit is dropped, and so is any hit once the
// queue is half full, so hits never crowd out the other events. Call it before recording the hit
// in victim.lastHitBy / lastHitTick.
inline constexpr u64 HIT_REPEAT_TICKS = 12; // 0.2 s at 60 Hz
void ReportHit(ecs::World& w, const Rig& victim, u8 attacker, HitWeapon weapon, Vec2 at, u64 tick);

} // namespace nuts_bolts::game
