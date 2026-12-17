#include "replay/state_hash.hpp"

#include "core/hash.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_hash.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_hash.hpp"

namespace nuts_bolts::game {

u64 simulationHash(ecs::World& w) {
    Fnv1a64 h;
    w.query<physics::Pose>().each([&](ecs::Entity, const physics::Pose& p) {
        h.value(p.position.x);
        h.value(p.position.y);
        h.value(p.angle);
    });
    h.value(b2World_GetStateHash(ecs::singleton<physics::PhysicsWorld>(w).id));
    hashEventState(w, h);
    hashRigState(w, h);
    return h.digest();
}

} // namespace nuts_bolts::game
