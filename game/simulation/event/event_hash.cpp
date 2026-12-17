#include "event/event_hash.hpp"

#include "ecs/world.hpp"
#include "event/event_components.hpp"

namespace nuts_bolts::game {

// The rules' state, not only the bodies: a score, a life or a clock that drifted is a desync
// even while every body is where it should be.
void hashEventState(ecs::World& w, Fnv1a64& h) {
    w.query<EventClock>().each([&](ecs::Entity, const EventClock& c) {
        h.value(c.started);
        h.value(c.ended);
        h.value(c.finishCount);
        h.value(c.eliminations);
        h.value(c.time);
        h.value(c.firstFinishTime);
    });
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        h.value(c.player);
        h.value(c.slot);
        h.value(c.design.count);
        h.value(c.respawnTimer);
        h.value(c.progress);
        h.value(c.finishTime);
        h.value(c.kos);
        h.value(c.goals);
        h.value(c.falls);
        h.value(c.lives);
        h.value(c.checkpoint);
        h.value(c.finished);
        h.value(c.finishPlace);
        h.value(c.eliminated);
        h.value(c.eliminatedOrder);
        h.value(c.edgeRoom);
        h.value(c.holdTime);
    });
    w.query<HillState>().each([&](ecs::Entity, const HillState& s) { h.value(s.nextBoulder); });
    w.query<Boulder>().each([&](ecs::Entity, const Boulder& b) { h.value(b.age); });
    w.query<Ghost>().each([&](ecs::Entity, const Ghost& g) {
        h.value(g.player);
        h.value(g.pos.x);
        h.value(g.pos.y);
        h.value(g.cooldown);
        h.value(g.drops);
    });
    w.query<RingState>().each([&](ecs::Entity, const RingState& r) {
        h.value(r.half);
        h.value(r.sweepAngle);
    });
    w.query<SumoState>().each([&](ecs::Entity, const SumoState& s) { h.value(s.half); });
    w.query<HeistState>().each([&](ecs::Entity, const HeistState& s) {
        h.value(s.resetTimer);
        h.value(s.lastTouch);
    });
}

} // namespace nuts_bolts::game
