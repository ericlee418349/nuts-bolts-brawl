#include "rig/game_events.hpp"

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

void PushGameEvent(ecs::World& w, const GameEvent& e) {
    GameEvents& ev = ecs::GetSingleton<GameEvents>(w);
    if (ev.events.size() < ev.events.capacity()) {
        ev.events.push_back(e);
    }
}

void ReportHit(ecs::World& w, const Rig& victim, u8 attacker, u8 part, Vec2 at, u64 tick) {
    if (victim.lastHitBy == attacker && tick - victim.lastHitTick < HIT_REPEAT_TICKS) {
        return;
    }
    GameEvents& ev = ecs::GetSingleton<GameEvents>(w);
    if (ev.events.size() * 2 >= ev.events.capacity()) {
        return;
    }
    ev.events.push_back(GameEvent{GameEventType::Hit, victim.player, at, attacker, part});
}

} // namespace nuts_bolts::game
