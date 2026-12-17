#include "replay/state_hash.hpp"

#include "core/hash.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_hash.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_hash.hpp"

namespace nuts_bolts::game {

u64 computeSimulationHash(ecs::World& w) {
    Fnv1a64 h;
    w.query<physics::Pose>().each([&](ecs::Entity, const physics::Pose& p) {
        h.addValue(p.position.x);
        h.addValue(p.position.y);
        h.addValue(p.angle);
    });
    h.addValue(b2World_GetStateHash(ecs::getSingleton<physics::PhysicsWorld>(w).id));
    hashContestState(w, h);
    hashRigState(w, h);
    return h.digest();
}

} // namespace nuts_bolts::game
