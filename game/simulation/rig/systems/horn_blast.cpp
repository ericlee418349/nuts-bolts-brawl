#include "rig/rig_systems.hpp"

#include <algorithm>
#include <cmath>

#include "core/fixed_vector.hpp"
#include "ecs/world.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

constexpr f32 HONK_FALLOFF = 0.5f;       // share of a blast's knockback lost at the edge of its reach
constexpr f32 HONK_MIN_DISTANCE = 0.05f; // closer than this, a blast pushes straight up

} // namespace

void ApplyHornBlastSystem(ecs::World& w, const ecs::TickContext&) {
    struct HornSource {
        Vec2 position;
        ecs::Entity owner;
    };
    // One blast per rig per tick: a rig covered in horns is louder, not stronger.
    FixedVector<HornSource, MAX_RIGS> blasts;
    w.Query<Horn, RigPart, Pose>().Each([&](ecs::Entity, Horn& h, const RigPart& p, const Pose& pose) {
        if (h.hasFired == 0) {
            return;
        }
        h.hasFired = 0;
        const bool isCounted = std::any_of(blasts.begin(), blasts.end(),
                                           [&](const HornSource& b) { return b.owner == p.owner; });
        if (!isCounted && !blasts.IsFull()) {
            blasts.push_back(HornSource{pose.position, p.owner});
        }
    });
    if (blasts.empty()) {
        return;
    }
    const PartStats& s = GetPartStats(GetActiveTuning(w), PartType::Horn);
    w.Query<Rig, RigidBody, Pose>().Each([&](ecs::Entity e, const Rig& rig, const RigidBody& rb,
                                             const Pose& pose) {
        for (const HornSource& b : blasts) {
            const Vec2 off = pose.position - b.position;
            const f32 dist = std::sqrt(LengthSq(off));
            if (b.owner == e || dist >= s.honkRadius) {
                continue;
            }
            const Vec2 dir = dist > HONK_MIN_DISTANCE ? off * (1.0f / dist) : Vec2{0.0f, 1.0f};
            const f32 impulse = s.knockback * rig.totalMass * (1.0f - HONK_FALLOFF * dist / s.honkRadius);
            b2Body_ApplyLinearImpulseToCenter(rb.id, b2Vec2{dir.x * impulse, (dir.y + PUNCH_LIFT) * impulse},
                                              true);
        }
    });
}

} // namespace nuts_bolts::game
