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

constexpr u32 MAX_MAGNETS = 16;      // magnets pulling at once (more are left idle)
constexpr f32 MAGNET_FALLOFF = 0.5f; // share of the pull lost at the edge of its reach
constexpr f32 MAGNET_MIN_DISTANCE = 0.1f;
constexpr f32 MAGNET_LOOSE_BOOST = 1.5f; // loose pieces are pulled this much harder than rigs

} // namespace

void ApplyMagnetPullSystem(ecs::World& w, const ecs::TickContext&) {
    struct MagnetSource {
        Vec2 position;
        b2BodyId body;
        ecs::Entity owner;
    };
    FixedVector<MagnetSource, MAX_MAGNETS> magnets;
    w.Query<Magnet, RigPart, RigidBody, Pose>().Each(
        [&](ecs::Entity, const Magnet& m, const RigPart& p, const RigidBody& rb, const Pose& pose) {
            if (m.isPulling != 0 && !magnets.IsFull() && w.Has<Rig>(p.owner)) {
                magnets.push_back(MagnetSource{pose.position, rb.id, p.owner});
            }
        });
    if (magnets.empty()) {
        return;
    }
    const PartStats& s = GetPartStats(GetActiveTuning(w), PartType::Magnet);
    // Every body of another rig or of a loose piece within reach is pulled in; the magnet is
    // pulled back just as hard, so a light rig drags itself to a heavy one.
    w.Query<RigPart, RigidBody, Pose>().Each(
        [&](ecs::Entity e, const RigPart& p, const RigidBody& rb, const Pose& pose) {
            for (const MagnetSource& m : magnets) {
                const Vec2 off = m.position - pose.position;
                const f32 dist = std::sqrt(LengthSq(off));
                if (p.owner == m.owner || dist >= s.reach || dist < MAGNET_MIN_DISTANCE) {
                    continue;
                }
                // Loose pieces lie flat on the floor: pulled harder, or the floor's friction wins.
                const f32 loose = w.Has<Debris>(e) ? MAGNET_LOOSE_BOOST : 1.0f;
                const f32 accel = loose * s.pull * (1.0f - MAGNET_FALLOFF * dist / s.reach);
                const Vec2 f = off * (accel * b2Body_GetMass(rb.id) / dist);
                b2Body_ApplyForceToCenter(rb.id, b2Vec2{f.x, f.y}, true);
                b2Body_ApplyForceToCenter(m.body, b2Vec2{-f.x, -f.y}, true);
            }
        });
}

} // namespace nuts_bolts::game
