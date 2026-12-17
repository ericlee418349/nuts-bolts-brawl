#pragma once

#include <box2d/box2d.h>

#include "blueprint/blueprint.hpp"
#include "ecs/entity.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::game {

// Builds a rig from a blueprint (spec 2.6 RigBuilder): one body per part in blueprint order,
// jointed to its parent, then the whole rig is lowered so its lowest point rests just above
// groundY. Returns the core entity. Not for use during iteration.
ecs::Entity spawnRig(ecs::World& w, const Blueprint& blueprint, u8 player, Vec2 at, f32 groundY);

// Spawns the bodies of rig's blueprint nodes from firstNode on (a freshly grafted subtree).
// Their parents must already have bodies. Velocities follow the parent body.
void spawnRigNodes(ecs::World& w, ecs::Entity rig, i32 firstNode);

// Recomputes Rig::totalMass and every PartStress::breakMass of the rig.
void recomputeRigMass(ecs::World& w, ecs::Entity rig);

// Destroys every body of an assembly (rig or debris cluster) and the root entity.
void destroyAssembly(ecs::World& w, ecs::Entity owner);

// World position and direction of a socket on a body of a rig or cluster (core or part).
struct SocketPose {
    Vec2 position;
    f32 angle;
};
SocketPose getSocketPose(ecs::World& w, ecs::Entity body, u32 socket);

} // namespace nuts_bolts::game
