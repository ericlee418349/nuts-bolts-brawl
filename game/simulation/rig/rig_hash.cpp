#include "rig/rig_hash.hpp"

#include "ecs/world.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

// Rig timers and meters: fuel, cooldowns and stress steer the next ticks, so a drift here is
// a desync before any body moves differently.
void hashRigState(ecs::World& w, Fnv1a64& h) {
    w.query<Rig>().each([&](ecs::Entity, const Rig& r) {
        h.value(r.player);
        h.value(r.jumpCooldown);
        h.value(r.breakCooldown);
        h.value(r.pickHold);
        h.value(r.breakCount);
        h.value(r.lastHitBy);
    });
    w.query<PartStress>().each([&](ecs::Entity, const PartStress& s) { h.value(s.stress); });
    w.query<Thruster>().each([&](ecs::Entity, const Thruster& t) {
        h.value(t.fuel);
        h.value(t.locked);
    });
    w.query<Punch>().each([&](ecs::Entity, const Punch& p) {
        h.value(p.timer);
        h.value(p.landed);
    });
    w.query<Horn>().each([&](ecs::Entity, const Horn& o) { h.value(o.cooldown); });
    w.query<Grip>().each([&](ecs::Entity, const Grip& g) {
        h.value(g.cooldown);
        h.value(g.closed);
    });
    w.query<Magnet>().each([&](ecs::Entity, const Magnet& m) { h.value(m.on); });
    w.query<Suction>().each([&](ecs::Entity, const Suction& s) {
        h.value(s.stuck);
        h.value(s.rest);
        h.value(static_cast<u8>(B2_IS_NON_NULL(s.joint) ? 1 : 0));
    });
    w.query<Tape>().each([&](ecs::Entity, const Tape& t) { h.value(t.count); });
}

} // namespace nuts_bolts::game
