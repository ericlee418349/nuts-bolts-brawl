#include "replay/state_hash.hpp"

#include "core/hash.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_hash.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_hash.hpp"

namespace nuts_bolts::game {

u64 ComputeSimulationHash(ecs::World& w) {
    Fnv1a64 h;
    w.Query<physics::Pose>().Each([&](ecs::Entity, const physics::Pose& p) {
        h.AddValue(p.position.x);
        h.AddValue(p.position.y);
        h.AddValue(p.angle);
    });
    h.AddValue(b2World_GetStateHash(ecs::GetSingleton<physics::PhysicsWorld>(w).id));
    HashContestState(w, h);
    HashRigState(w, h);
    return h.Digest();
}

} // namespace nuts_bolts::game
