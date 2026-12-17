#include "rig/rig_systems.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "parts/part_catalog.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_assembly.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

} // namespace

void BreakPartSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = GetActiveTuning(w);
    const u64 tick = ecs::GetSingleton<ArenaState>(w).tick;
    struct Candidate {
        ecs::Entity rig;
        ecs::Entity part;
        f32 stress = 0.0f;
    };
    std::array<Candidate, MAX_RIGS> worst{};
    u32 worstCount = 0;
    w.Query<RigPart, PartJoint, RigidBody, PartStress>().Each(
        [&](ecs::Entity e, const RigPart& p, const PartJoint& j, const RigidBody& rb, PartStress& ps) {
            const Rig* rig = w.Get<Rig>(p.owner);
            if (rig == nullptr) {
                ps.hitImpulse = 0.0f;
                return;
            }
            const PartStats& s = GetPartStats(t, p.type);
            const b2Vec2 f = b2Joint_GetConstraintForce(j.id);
            f32 linear = std::sqrt(f.x * f.x + f.y * f.y);
            if (GetPartGeometry(p.type).joint == JointType::Prismatic) {
                // Along the axis the load comes from the part's own motor and end stops.
                const b2Vec2 axis = b2Body_GetWorldVector(rb.id, b2Vec2{1.0f, 0.0f});
                linear = std::fabs(f.x * -axis.y + f.y * axis.x);
            }
            const f32 angular = std::fabs(b2Joint_GetConstraintTorque(j.id)) / s.lever;
            const f32 jointScale = rig->isTouchingHazard != 0 ? t.hitScale.hazardJoint : 1.0f;
            const f32 jointStress = std::max(linear, angular) * ctx.dt * jointScale /
                                    (ps.breakMass * s.breakDv * t.breakMultiplier);
            const f32 hitStress = ps.hitImpulse / (b2Body_GetMass(rb.id) * s.hitDv * t.breakMultiplier);
            ps.hitImpulse = 0.0f;
            const f32 stress = std::max(jointStress, hitStress);
            ps.stress = std::max(stress, ps.stress - t.stressDecayPerSec * ctx.dt);
            const f32 age = static_cast<f32>(tick - ps.spawnTick) * ctx.dt;
            if (stress <= 1.0f || age <= t.breakGraceSeconds || rig->breakCooldown > 0.0f) {
                return;
            }
            u32 slot = 0;
            while (slot < worstCount && worst[slot].rig != p.owner) {
                ++slot;
            }
            if (slot == worstCount) {
                if (worstCount == MAX_RIGS) {
                    return;
                }
                worst[worstCount++] = Candidate{p.owner, e, stress};
            } else if (stress > worst[slot].stress) {
                worst[slot] = Candidate{p.owner, e, stress};
            }
        });
    for (u32 i = 0; i < worstCount; ++i) {
        DetachPart(w, worst[i].part);
        w.Get<Rig>(worst[i].rig)->breakCooldown = t.breakCooldownSeconds;
    }
    w.Query<Rig>().Each([](ecs::Entity, Rig& r) { r.isTouchingHazard = 0; });
}

} // namespace nuts_bolts::game
