#include "rig/rig_systems.hpp"

#include <cmath>

#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"
#include "rig/game_events.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

// What a rig body hit with, as a GameEvent part: its PartType, or BODY_PART for the core.
u8 GetHitPart(const RigPart& p) {
    return p.node == CORE_PARENT ? BODY_PART : static_cast<u8>(p.type);
}

} // namespace

void AccumulateHitSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = GetActiveTuning(w);
    const HitScaleTuning& k = t.hitScale;
    w.Query<RigPart, RigidBody, PartStress>().Each([&](ecs::Entity, const RigPart& p, const RigidBody& rb,
                                                       PartStress& stress) {
        Rig* rig = w.Get<Rig>(p.owner);
        if (rig == nullptr) {
            return;
        }
        ForEachTouching(rb.id, [&](b2ShapeId other, Vec2 at, const b2Manifold& m) {
            const b2BodyId otherBody = b2Shape_GetBody(other);
            const b2BodyType type = b2Body_GetType(otherBody);
            if (type == b2_staticBody || b2Shape_IsSensor(other)) {
                return; // terrain: landing never breaks anything
            }
            f32 impulse = 0.0f;
            for (int i = 0; i < m.pointCount; ++i) {
                impulse += m.points[i].totalNormalImpulse + std::fabs(m.points[i].tangentImpulse);
            }
            f32 scale = 1.0f;
            if (type == b2_kinematicBody) {
                scale = k.hazard;
                rig->isTouchingHazard = 1;
            } else {
                const ecs::Entity oe = physics::GetBodyEntity(other);
                const RigPart* op = w.IsAlive(oe) ? w.Get<RigPart>(oe) : nullptr;
                if (op != nullptr) {
                    if (op->owner == p.owner) {
                        return;
                    }
                    if (const Rig* attacker = w.Get<Rig>(op->owner)) {
                        scale = k.rig * (op->node == CORE_PARENT ? 1.0f : GetPartStats(t, op->type).damage);
                        if (impulse >= t.attackImpulseMin) { // credit for knocking this rig out
                            ReportHit(w, *rig, attacker->player, GetHitPart(*op), at, ctx.tick);
                            rig->lastHitBy = attacker->player;
                            rig->lastHitPart = GetHitPart(*op);
                            rig->lastHitTick = ctx.tick;
                        }
                    } else if (const DebrisCluster* dc = w.Get<DebrisCluster>(op->owner)) {
                        scale = dc->formerOwner == rig->player ? k.ownDebris : k.debris;
                    }
                } else if (const HitSource* hs = w.IsAlive(oe) ? w.Get<HitSource>(oe) : nullptr) {
                    scale = hs->scale;
                }
                if (const DroppedBy* by = w.IsAlive(oe) ? w.Get<DroppedBy>(oe) : nullptr;
                    by != nullptr && by->player != rig->player) {
                    rig->lastHitBy = by->player;
                    rig->lastHitPart = 0xff;
                    rig->lastHitTick = ctx.tick;
                }
            }
            stress.hitImpulse += impulse * scale;
        });
    });
}

} // namespace nuts_bolts::game
