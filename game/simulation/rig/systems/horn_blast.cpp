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

void hornBlastSystem(ecs::World& w, const ecs::TickContext&) {
    struct Blast {
        Vec2 at;
        ecs::Entity owner;
    };
    // One blast per rig per tick: a rig covered in horns is louder, not stronger.
    FixedVector<Blast, kMaxRigs> blasts;
    w.query<Horn, RigPart, Pose>().each([&](ecs::Entity, Horn& h, const RigPart& p, const Pose& pose) {
        if (h.fired == 0) {
            return;
        }
        h.fired = 0;
        const bool counted =
            std::any_of(blasts.begin(), blasts.end(), [&](const Blast& b) { return b.owner == p.owner; });
        if (!counted && !blasts.full()) {
            blasts.push_back(Blast{pose.position, p.owner});
        }
    });
    if (blasts.empty()) {
        return;
    }
    const PartStats& s = partStats(activeTuning(w), PartType::Horn);
    w.query<Rig, RigidBody, Pose>().each([&](ecs::Entity e, const Rig& rig, const RigidBody& rb,
                                             const Pose& pose) {
        for (const Blast& b : blasts) {
            const Vec2 off = pose.position - b.at;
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
