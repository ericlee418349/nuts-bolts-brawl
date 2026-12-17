#include "Rig/RigSystems.hpp"

#include <algorithm>

#include "Ecs/EventWorld.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigComponents.hpp"
#include "Rig/RigEvents.hpp"
#include "Rig/RigUtil.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

} // namespace

void UpdateSuctionSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = GetActiveTuning(w);
    const PartStats& s = GetPartStats(t, PartType::Suction);
    const b2WorldId world = ecs::GetSingleton<physics::PhysicsWorld>(w).id;
    w.Query<RigPart, RigidBody, Suction>().Each(
        [&](ecs::Entity, const RigPart& p, const RigidBody& rb, Suction& cup) {
            if (!b2Joint_IsValid(cup.joint)) {
                cup.joint = b2_nullJointId; // the surface went away
            }
            cup.restSeconds = std::max(0.0f, cup.restSeconds - ctx.dt);
            const Rig* rig = w.Get<Rig>(p.owner);
            const bool isStuck = B2_IS_NON_NULL(cup.joint);
            if (isStuck) {
                cup.stuckSeconds += ctx.dt;
                // Let go when the key is released, the time is up, it is torn off, or the foot came off its
                // rig.
                if (rig == nullptr || cup.wantsStick == 0 || cup.stuckSeconds >= s.holdTime ||
                    IsTornLoose(cup.joint, rig->totalMass, s.grabDv * t.breakMultiplier, ctx.dt)) {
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
            ForEachTouching(rb.id, [&](b2ShapeId other, Vec2 contact, const b2Manifold&) {
                const b2BodyId surface = b2Shape_GetBody(other);
                if (B2_IS_NON_NULL(cup.joint) || b2Shape_IsSensor(other) ||
                    b2Body_GetType(surface) == b2_dynamicBody) {
                    return;
                }
                cup.joint = CreateWeldAt(world, surface, rb.id, contact);
                ecs::SendEvent(w, GrabEvent{rig->player, PartType::Suction, contact});
            });
        });
}

} // namespace nuts_bolts::game
