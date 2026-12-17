#include "Rig/RigSystems.hpp"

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

void UpdateGripSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = GetActiveTuning(w);
    const b2WorldId world = ecs::GetSingleton<physics::PhysicsWorld>(w).id;
    w.Query<RigPart, RigidBody, Grip>().Each(
        [&](ecs::Entity, const RigPart& p, const RigidBody& rb, Grip& g) {
            const Rig* rig = w.Get<Rig>(p.owner);
            g.cooldown -= ctx.dt;
            if (!b2Joint_IsValid(g.joint)) {
                g.joint = b2_nullJointId; // the held body was destroyed
            }
            if (rig == nullptr) {
                return;
            }
            const PartStats& s = GetPartStats(t, p.type);
            if (g.isClosed != 0 && B2_IS_NULL(g.joint) && g.cooldown <= 0.0f) {
                bool hasGrabbed = false;
                ForEachTouching(rb.id, [&](b2ShapeId other, Vec2 contact, const b2Manifold&) {
                    if (hasGrabbed || b2Shape_IsSensor(other) ||
                        b2Shape_GetFilter(other).groupIndex == GetRigGroup(rig->player)) {
                        return;
                    }
                    g.joint = CreateWeldAt(world, rb.id, b2Shape_GetBody(other), contact);
                    hasGrabbed = true;
                    ecs::SendEvent(w, GrabEvent{rig->player, PartType::Claw, contact});
                });
                return;
            }
            if (B2_IS_NON_NULL(g.joint) &&
                IsTornLoose(g.joint, rig->totalMass, s.grabDv * t.breakMultiplier, ctx.dt)) {
                ReleaseGrip(g);
                g.cooldown = s.regrabDelay;
            }
        });
}

} // namespace nuts_bolts::game
