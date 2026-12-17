#pragma once

#include "ecs/entity.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Taking rigs apart and putting pieces back on, while an arena runs.

// Breaks part (and its subtree) off its rig into a new debris cluster. Returns the cluster.
ecs::Entity detachPart(ecs::World& w, ecs::Entity part);
// Attaches a debris cluster to the rig at the free socket nearest to it. Fails (returning
// false, cluster untouched) if the rig is full or has no free socket.
bool attachCluster(ecs::World& w, ecs::Entity rig, ecs::Entity cluster);

} // namespace nuts_bolts::game
