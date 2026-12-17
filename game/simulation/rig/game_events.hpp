#pragma once

#include "core/math.hpp"
#include "core/types.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

// Adds an event to this tick's GameEvents; dropped when the reserved buffer is full, so a
// busy tick never allocates.
void PushGameEvent(ecs::World& w, const GameEvent& e);

// Reports a hard hit on victim by attacker at a world point (GameEventType::Hit), for the view's
// impact stars. A repeat by the same attacker within HIT_REPEAT_TICKS of its last counted hit is
// dropped, and so is any hit once the buffer is half full, so hits never crowd out the events
// the rules read. Call it before recording the hit in victim.lastHitBy / lastHitTick.
inline constexpr u64 HIT_REPEAT_TICKS = 12; // 0.2 s at 60 Hz
void ReportHit(ecs::World& w, const Rig& victim, u8 attacker, u8 part, Vec2 at, u64 tick);

} // namespace nuts_bolts::game
