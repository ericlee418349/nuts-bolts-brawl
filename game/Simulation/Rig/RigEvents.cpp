#include "Rig/RigEvents.hpp"

#include "Ecs/EventWorld.hpp"
#include "Ecs/World.hpp"

namespace nuts_bolts::game {

void RegisterRigEvents(ecs::World& events) {
    events.RegisterComponent<JumpEvent>("JumpEvent");
    events.RegisterComponent<PartFiredEvent>("PartFiredEvent");
    events.RegisterComponent<GrabEvent>("GrabEvent");
    events.RegisterComponent<BreakEvent>("BreakEvent");
    events.RegisterComponent<AttachEvent>("AttachEvent");
    events.RegisterComponent<RigHitEvent>("RigHitEvent");
}

void ReportHit(ecs::World& w, const Rig& victim, u8 attacker, HitWeapon weapon, Vec2 at, u64 tick) {
    if (victim.lastHitBy == attacker && tick - victim.lastHitTick < HIT_REPEAT_TICKS) {
        return;
    }
    const ecs::EventQueue& queue = ecs::GetEventQueue(w);
    if (queue.count * 2 >= queue.capacity) {
        return;
    }
    ecs::SendEvent(w, RigHitEvent{victim.player, attacker, weapon, at});
}

} // namespace nuts_bolts::game
