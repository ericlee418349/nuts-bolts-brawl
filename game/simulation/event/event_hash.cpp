#include "event/event_hash.hpp"

#include "ecs/world.hpp"
#include "event/event_components.hpp"

namespace nuts_bolts::game {

// The rules' state, not only the bodies: a score, a life or a clock that drifted is a desync
// even while every body is where it should be.
void hashContestState(ecs::World& w, Fnv1a64& h) {
    w.query<ContestClock>().each([&](ecs::Entity, const ContestClock& c) {
        h.addValue(c.isStarted);
        h.addValue(c.isEnded);
        h.addValue(c.finishCount);
        h.addValue(c.eliminations);
        h.addValue(c.time);
        h.addValue(c.firstFinishTime);
    });
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        h.addValue(c.player);
        h.addValue(c.startSlotIndex);
        h.addValue(c.design.count);
        h.addValue(c.respawnTimer);
        h.addValue(c.progress);
        h.addValue(c.finishTime);
        h.addValue(c.ringKnockouts);
        h.addValue(c.goals);
        h.addValue(c.falls);
        h.addValue(c.lives);
        h.addValue(c.checkpoint);
        h.addValue(c.isFinished);
        h.addValue(c.finishPlace);
        h.addValue(c.isEliminated);
        h.addValue(c.eliminatedOrder);
        h.addValue(c.edgeRoom);
        h.addValue(c.holdTime);
    });
    w.query<HillState>().each([&](ecs::Entity, const HillState& s) { h.addValue(s.nextBoulderTime); });
    w.query<Boulder>().each([&](ecs::Entity, const Boulder& b) { h.addValue(b.ageSeconds); });
    w.query<Ghost>().each([&](ecs::Entity, const Ghost& g) {
        h.addValue(g.player);
        h.addValue(g.position.x);
        h.addValue(g.position.y);
        h.addValue(g.cooldown);
        h.addValue(g.drops);
    });
    w.query<RingState>().each([&](ecs::Entity, const RingState& r) {
        h.addValue(r.halfWidth);
        h.addValue(r.sweepAngle);
    });
    w.query<SumoState>().each([&](ecs::Entity, const SumoState& s) { h.addValue(s.halfWidth); });
    w.query<HeistState>().each([&](ecs::Entity, const HeistState& s) {
        h.addValue(s.resetTimer);
        h.addValue(s.lastTouchPlayer);
    });
}

} // namespace nuts_bolts::game
