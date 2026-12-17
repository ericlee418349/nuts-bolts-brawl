#include "rig/rig_systems.hpp"

#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

} // namespace

void rigGroundSystem(ecs::World& w, const ecs::TickContext&) {
    w.query<Rig>().each([](ecs::Entity, Rig& r) { r.grounded = 0; });
    w.query<RigPart, RigidBody>().each([&](ecs::Entity, const RigPart& p, const RigidBody& rb) {
        Rig* rig = w.get<Rig>(p.owner);
        if (rig == nullptr || rig->grounded != 0) {
            return;
        }
        forEachTouching(rb.id, [&](b2ShapeId other, Vec2, const b2Manifold&) {
            if (!b2Shape_IsSensor(other) && b2Shape_GetFilter(other).groupIndex != rigGroup(rig->player)) {
                rig->grounded = 1;
            }
        });
    });
}

} // namespace nuts_bolts::game
