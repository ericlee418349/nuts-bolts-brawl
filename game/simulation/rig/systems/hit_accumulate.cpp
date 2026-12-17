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

// What a rig body hit with, as a GameEvent part: its PartType, or kBodyPart for the core.
u8 hitPart(const RigPart& p) {
    return p.node == kCoreParent ? kBodyPart : static_cast<u8>(p.type);
}

} // namespace

void hitAccumulateSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = activeTuning(w);
    const HitScaleTuning& k = t.hitScale;
    w.query<RigPart, RigidBody, PartStress>().each(
        [&](ecs::Entity, const RigPart& p, const RigidBody& rb, PartStress& stress) {
            Rig* rig = w.get<Rig>(p.owner);
            if (rig == nullptr) {
                return;
            }
            forEachTouching(rb.id, [&](b2ShapeId other, Vec2 at, const b2Manifold& m) {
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
                    rig->hazardTouch = 1;
                } else {
                    const ecs::Entity oe = physics::entityOf(other);
                    const RigPart* op = w.alive(oe) ? w.get<RigPart>(oe) : nullptr;
                    if (op != nullptr) {
                        if (op->owner == p.owner) {
                            return;
                        }
                        if (const Rig* attacker = w.get<Rig>(op->owner)) {
                            scale = k.rig * (op->node == kCoreParent ? 1.0f : partStats(t, op->type).damage);
                            if (impulse >= t.attackImpulseMin) { // credit for knocking this rig out
                                reportHit(w, *rig, attacker->player, hitPart(*op), at, ctx.tick);
                                rig->lastHitBy = attacker->player;
                                rig->lastHitPart = hitPart(*op);
                                rig->lastHitTick = ctx.tick;
                            }
                        } else if (const DebrisCluster* dc = w.get<DebrisCluster>(op->owner)) {
                            scale = dc->formerOwner == rig->player ? k.ownDebris : k.debris;
                        }
                    } else if (const HitSource* hs = w.alive(oe) ? w.get<HitSource>(oe) : nullptr) {
                        scale = hs->scale;
                    }
                    if (const DroppedBy* by = w.alive(oe) ? w.get<DroppedBy>(oe) : nullptr;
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
