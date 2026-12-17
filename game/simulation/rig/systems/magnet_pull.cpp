#include "rig/rig_systems.hpp"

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

constexpr u32 kMaxMagnets = 16;      // magnets pulling at once (more are left idle)
constexpr f32 kMagnetFalloff = 0.5f; // share of the pull lost at the edge of its reach
constexpr f32 kMagnetMinDistance = 0.1f;
constexpr f32 kMagnetLooseBoost = 1.5f; // loose pieces are pulled this much harder than rigs

} // namespace

void applyMagnetPullSystem(ecs::World& w, const ecs::TickContext&) {
    struct MagnetSource {
        Vec2 position;
        b2BodyId body;
        ecs::Entity owner;
    };
    FixedVector<MagnetSource, kMaxMagnets> magnets;
    w.query<Magnet, RigPart, RigidBody, Pose>().each(
        [&](ecs::Entity, const Magnet& m, const RigPart& p, const RigidBody& rb, const Pose& pose) {
            if (m.isPulling != 0 && !magnets.isFull() && w.has<Rig>(p.owner)) {
                magnets.push_back(MagnetSource{pose.position, rb.id, p.owner});
            }
        });
    if (magnets.empty()) {
        return;
    }
    const PartStats& s = getPartStats(getActiveTuning(w), PartType::Magnet);
    // Every body of another rig or of a loose piece within reach is pulled in; the magnet is
    // pulled back just as hard, so a light rig drags itself to a heavy one.
    w.query<RigPart, RigidBody, Pose>().each(
        [&](ecs::Entity e, const RigPart& p, const RigidBody& rb, const Pose& pose) {
            for (const MagnetSource& m : magnets) {
                const Vec2 off = m.position - pose.position;
                const f32 dist = std::sqrt(lengthSq(off));
                if (p.owner == m.owner || dist >= s.reach || dist < kMagnetMinDistance) {
                    continue;
                }
                // Loose pieces lie flat on the floor: pulled harder, or the floor's friction wins.
                const f32 loose = w.has<Debris>(e) ? kMagnetLooseBoost : 1.0f;
                const f32 accel = loose * s.pull * (1.0f - kMagnetFalloff * dist / s.reach);
                const Vec2 f = off * (accel * b2Body_GetMass(rb.id) / dist);
                b2Body_ApplyForceToCenter(rb.id, b2Vec2{f.x, f.y}, true);
                b2Body_ApplyForceToCenter(m.body, b2Vec2{-f.x, -f.y}, true);
            }
        });
}

} // namespace nuts_bolts::game
