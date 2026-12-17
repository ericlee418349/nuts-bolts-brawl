#include "rig/rig_systems.hpp"

#include <array>
#include <cmath>

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_spawn.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

bool IsFinite(Vec2 v) {
    return std::isfinite(v.x) && std::isfinite(v.y);
}

} // namespace

void EnforceBodyLimitsSystem(ecs::World& w, const ecs::TickContext&) {
    const Tuning& t = GetActiveTuning(w);
    const f32 killY = ecs::GetSingleton<ArenaState>(w).killY;
    w.Query<RigidBody>().Each([&](ecs::Entity, const RigidBody& rb) {
        if (b2Body_GetType(rb.id) != b2_dynamicBody) {
            return;
        }
        const b2Vec2 v = b2Body_GetLinearVelocity(rb.id);
        const f32 speed = std::sqrt(v.x * v.x + v.y * v.y);
        if (speed > t.maxLinearSpeed) {
            const f32 k = t.maxLinearSpeed / speed;
            b2Body_SetLinearVelocity(rb.id, b2Vec2{v.x * k, v.y * k});
        }
        const f32 spin = b2Body_GetAngularVelocity(rb.id);
        if (std::fabs(spin) > t.maxAngularSpeed) {
            b2Body_SetAngularVelocity(rb.id, spin > 0.0f ? t.maxAngularSpeed : -t.maxAngularSpeed);
        }
    });
    std::array<ecs::Entity, 32> lost{};
    u32 lostCount = 0;
    w.Query<DebrisCluster>().Each([&](ecs::Entity e, const DebrisCluster& dc) {
        const Pose* p = w.Get<Pose>(dc.root);
        if ((p == nullptr || p->position.y < killY || !IsFinite(p->position)) && lostCount < lost.size()) {
            lost[lostCount++] = e;
        }
    });
    for (u32 i = 0; i < lostCount; ++i) {
        DestroyAssembly(w, lost[i]);
    }
    w.Query<Rig, Pose>().Each([&](ecs::Entity, Rig& rig, const Pose& p) {
        if (p.position.y < killY || !IsFinite(p.position)) {
            rig.needsRespawn = 1;
        }
    });
}

} // namespace nuts_bolts::game
