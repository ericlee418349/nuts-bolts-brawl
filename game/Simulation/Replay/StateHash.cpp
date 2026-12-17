#include "Replay/StateHash.hpp"

#include "Contest/ContestHash.hpp"
#include "Core/Hash.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsComponents.hpp"
#include "Rig/RigHash.hpp"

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
