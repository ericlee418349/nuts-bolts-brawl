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

constexpr f32 kHonkFalloff = 0.5f;      // share of a blast's knockback lost at the edge of its reach
constexpr f32 kHonkMinDistance = 0.05f; // closer than this, a blast pushes straight up

} // namespace

void applyHornBlastSystem(ecs::World& w, const ecs::TickContext&) {
    struct HornSource {
        Vec2 position;
        ecs::Entity owner;
    };
    // One blast per rig per tick: a rig covered in horns is louder, not stronger.
    FixedVector<HornSource, kMaxRigs> blasts;
    w.query<Horn, RigPart, Pose>().each([&](ecs::Entity, Horn& h, const RigPart& p, const Pose& pose) {
        if (h.hasFired == 0) {
            return;
        }
        h.hasFired = 0;
        const bool isCounted = std::any_of(blasts.begin(), blasts.end(),
                                           [&](const HornSource& b) { return b.owner == p.owner; });
        if (!isCounted && !blasts.isFull()) {
            blasts.push_back(HornSource{pose.position, p.owner});
        }
    });
    if (blasts.empty()) {
        return;
    }
    const PartStats& s = getPartStats(getActiveTuning(w), PartType::Horn);
    w.query<Rig, RigidBody, Pose>().each([&](ecs::Entity e, const Rig& rig, const RigidBody& rb,
                                             const Pose& pose) {
        for (const HornSource& b : blasts) {
            const Vec2 off = pose.position - b.position;
            const f32 dist = std::sqrt(lengthSq(off));
            if (b.owner == e || dist >= s.honkRadius) {
                continue;
            }
            const Vec2 dir = dist > kHonkMinDistance ? off * (1.0f / dist) : Vec2{0.0f, 1.0f};
            const f32 impulse = s.knockback * rig.totalMass * (1.0f - kHonkFalloff * dist / s.honkRadius);
            b2Body_ApplyLinearImpulseToCenter(rb.id, b2Vec2{dir.x * impulse, (dir.y + kPunchLift) * impulse},
                                              true);
        }
    });
}

} // namespace nuts_bolts::game
