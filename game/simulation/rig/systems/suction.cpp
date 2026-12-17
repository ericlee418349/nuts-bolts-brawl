#include "rig/rig_systems.hpp"

#include <algorithm>

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

} // namespace

void updateSuctionSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = getActiveTuning(w);
    const PartStats& s = getPartStats(t, PartType::Suction);
    const b2WorldId world = ecs::getSingleton<physics::PhysicsWorld>(w).id;
    w.query<RigPart, RigidBody, Suction>().each([&](ecs::Entity, const RigPart& p, const RigidBody& rb,
                                                    Suction& cup) {
        if (!b2Joint_IsValid(cup.joint)) {
            cup.joint = b2_nullJointId; // the surface went away
        }
        cup.restSeconds = std::max(0.0f, cup.restSeconds - ctx.dt);
        const Rig* rig = w.get<Rig>(p.owner);
        const bool isStuck = B2_IS_NON_NULL(cup.joint);
        if (isStuck) {
            cup.stuckSeconds += ctx.dt;
            // Let go when the key is released, the time is up, it is torn off, or the foot came off its
            // rig.
            if (rig == nullptr || cup.wantsStick == 0 || cup.stuckSeconds >= s.holdTime ||
                isTornLoose(cup.joint, rig->totalMass, s.grabDv * t.breakMultiplier, ctx.dt)) {
                b2DestroyJoint(cup.joint);
                cup.joint = b2_nullJointId;
                cup.restSeconds = s.regrabDelay;
            }
            return;
        }
        cup.stuckSeconds = 0.0f;
        if (rig == nullptr || cup.wantsStick == 0 || cup.restSeconds > 0.0f) {
            return;
        }
        // Only the level sticks: floors, walls, hazards. Rigs and loose pieces are the claw's job.
        forEachTouching(rb.id, [&](b2ShapeId other, Vec2 contact, const b2Manifold&) {
            const b2BodyId surface = b2Shape_GetBody(other);
            if (B2_IS_NON_NULL(cup.joint) || b2Shape_IsSensor(other) ||
                b2Body_GetType(surface) == b2_dynamicBody) {
                return;
            }
            cup.joint = createWeldAt(world, surface, rb.id, contact);
            pushRigEvent(w, GameEventType::Grab, rig->player, contact, static_cast<u8>(PartType::Suction));
        });
    });
}

} // namespace nuts_bolts::game
