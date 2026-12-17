#include "rig/rig_systems.hpp"

#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

} // namespace

void UpdateRigGroundedSystem(ecs::World& w, const ecs::TickContext&) {
    w.Query<Rig>().Each([](ecs::Entity, Rig& r) { r.isGrounded = 0; });
    w.Query<RigPart, RigidBody>().Each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        Rig* rig = w.Get<Rig>(p.owner);
        if (rig == nullptr || rig->isGrounded != 0) {
            return;
        }
        ForEachTouching(rb.id, [&](b2ShapeId other, Vec2, const b2Manifold&) {
            if (!b2Shape_IsSensor(other) && b2Shape_GetFilter(other).groupIndex != GetRigGroup(rig->player)) {
                rig->isGrounded = 1;
            }
        });
    });
}

} // namespace nuts_bolts::game
