#include "rig/rig_hash.hpp"

#include "ecs/world.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

// Rig timers and meters: fuel, cooldowns and stress steer the next ticks, so a drift here is
// a desync before any body moves differently.
void HashRigState(ecs::World& w, Fnv1a64& h) {
    w.Query<Rig>().Each([&](ecs::Entity, const Rig& r) {
        h.AddValue(r.player);
        h.AddValue(r.jumpCooldown);
        h.AddValue(r.breakCooldown);
        h.AddValue(r.pickHold);
        h.AddValue(r.breakCount);
        h.AddValue(r.lastHitBy);
    });
    w.Query<PartStress>().Each([&](ecs::Entity, const PartStress& s) { h.AddValue(s.stress); });
    w.Query<Thruster>().Each([&](ecs::Entity, const Thruster& t) {
        h.AddValue(t.fuel);
        h.AddValue(t.isLocked);
    });
    w.Query<Punch>().Each([&](ecs::Entity, const Punch& p) {
        h.AddValue(p.timer);
        h.AddValue(p.hasLanded);
    });
    w.Query<Horn>().Each([&](ecs::Entity, const Horn& o) { h.AddValue(o.cooldown); });
    w.Query<Grip>().Each([&](ecs::Entity, const Grip& g) {
        h.AddValue(g.cooldown);
        h.AddValue(g.isClosed);
    });
    w.Query<Magnet>().Each([&](ecs::Entity, const Magnet& m) { h.AddValue(m.isPulling); });
    w.Query<Suction>().Each([&](ecs::Entity, const Suction& s) {
        h.AddValue(s.stuckSeconds);
        h.AddValue(s.restSeconds);
        h.AddValue(static_cast<u8>(B2_IS_NON_NULL(s.joint) ? 1 : 0));
    });
    w.Query<Tape>().Each([&](ecs::Entity, const Tape& t) { h.AddValue(t.count); });
}

} // namespace nuts_bolts::game
