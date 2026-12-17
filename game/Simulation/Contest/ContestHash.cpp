#include "Contest/ContestHash.hpp"

#include "Contest/ContestComponents.hpp"
#include "Ecs/World.hpp"

namespace nuts_bolts::game {

// The rules' state, not only the bodies: a score, a life or a clock that drifted is a desync
// even while every body is where it should be.
void HashContestState(ecs::World& w, Fnv1a64& h) {
    w.Query<ContestClock>().Each([&](ecs::Entity, const ContestClock& c) {
        h.AddValue(c.isStarted);
        h.AddValue(c.isEnded);
        h.AddValue(c.finishCount);
        h.AddValue(c.eliminations);
        h.AddValue(c.time);
        h.AddValue(c.firstFinishTime);
    });
    w.Query<Contestant>().Each([&](ecs::Entity, const Contestant& c) {
        h.AddValue(c.player);
        h.AddValue(c.startSlotIndex);
        h.AddValue(c.design.count);
        h.AddValue(c.respawnTimer);
        h.AddValue(c.progress);
        h.AddValue(c.finishTime);
        h.AddValue(c.ringKnockouts);
        h.AddValue(c.goals);
        h.AddValue(c.falls);
        h.AddValue(c.lives);
        h.AddValue(c.checkpoint);
        h.AddValue(c.isFinished);
        h.AddValue(c.finishPlace);
        h.AddValue(c.isEliminated);
        h.AddValue(c.eliminatedOrder);
        h.AddValue(c.edgeRoom);
        h.AddValue(c.holdTime);
    });
    w.Query<HillState>().Each([&](ecs::Entity, const HillState& s) { h.AddValue(s.nextBoulderTime); });
    w.Query<Boulder>().Each([&](ecs::Entity, const Boulder& b) { h.AddValue(b.ageSeconds); });
    w.Query<Ghost>().Each([&](ecs::Entity, const Ghost& g) {
        h.AddValue(g.player);
        h.AddValue(g.position.x);
        h.AddValue(g.position.y);
        h.AddValue(g.cooldown);
        h.AddValue(g.drops);
    });
    w.Query<RingState>().Each([&](ecs::Entity, const RingState& r) {
        h.AddValue(r.halfWidth);
        h.AddValue(r.sweepAngle);
    });
    w.Query<SumoState>().Each([&](ecs::Entity, const SumoState& s) { h.AddValue(s.halfWidth); });
    w.Query<HeistState>().Each([&](ecs::Entity, const HeistState& s) {
        h.AddValue(s.resetTimer);
        h.AddValue(s.lastTouchPlayer);
    });
}

} // namespace nuts_bolts::game
