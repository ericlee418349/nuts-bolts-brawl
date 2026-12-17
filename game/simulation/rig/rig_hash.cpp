#include "rig/rig_hash.hpp"

#include "ecs/world.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

// Rig timers and meters: fuel, cooldowns and stress steer the next ticks, so a drift here is
// a desync before any body moves differently.
void hashRigState(ecs::World& w, Fnv1a64& h) {
    w.query<Rig>().each([&](ecs::Entity, const Rig& r) {
        h.addValue(r.player);
        h.addValue(r.jumpCooldown);
        h.addValue(r.breakCooldown);
        h.addValue(r.pickHold);
        h.addValue(r.breakCount);
        h.addValue(r.lastHitBy);
    });
    w.query<PartStress>().each([&](ecs::Entity, const PartStress& s) { h.addValue(s.stress); });
    w.query<Thruster>().each([&](ecs::Entity, const Thruster& t) {
        h.addValue(t.fuel);
        h.addValue(t.isLocked);
    });
    w.query<Punch>().each([&](ecs::Entity, const Punch& p) {
        h.addValue(p.timer);
        h.addValue(p.hasLanded);
    });
    w.query<Horn>().each([&](ecs::Entity, const Horn& o) { h.addValue(o.cooldown); });
    w.query<Grip>().each([&](ecs::Entity, const Grip& g) {
        h.addValue(g.cooldown);
        h.addValue(g.isClosed);
    });
    w.query<Magnet>().each([&](ecs::Entity, const Magnet& m) { h.addValue(m.isPulling); });
    w.query<Suction>().each([&](ecs::Entity, const Suction& s) {
        h.addValue(s.stuckSeconds);
        h.addValue(s.restSeconds);
        h.addValue(static_cast<u8>(B2_IS_NON_NULL(s.joint) ? 1 : 0));
    });
    w.query<Tape>().each([&](ecs::Entity, const Tape& t) { h.addValue(t.count); });
}

} // namespace nuts_bolts::game
