#include "event/event_systems.hpp"

#include <cmath>

#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_util.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

constexpr f32 kTwoPi = 6.28318530718f;

} // namespace

void hazardMotionSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const EventClock& clock = eventClock(w);
    const f32 t = clock.started != 0 ? clock.time + ctx.dt : 0.0f; // where to be after this step
    w.query<KinematicPath, RigidBody>().each([&](ecs::Entity, const KinematicPath& path,
                                                 const RigidBody& rb) {
        Vec2 pos = path.anchor;
        f32 angle = 0.0f;
        switch (path.kind) {
        case PathKind::Pendulum:
            angle = path.amplitude * std::sin(kTwoPi * t / path.period + path.phase);
            break;
        case PathKind::Pusher:
            pos.x += path.amplitude * std::sin(kTwoPi * t / path.period + path.phase);
            break;
        case PathKind::Sweeper: {
            const RingState& ring = ecs::singleton<RingState>(w);
            angle =
                ring.sweepAngle +
                (clock.started != 0 ? sweepSpeed(activeTuning(w).levels.ring, clock.time) * ctx.dt : 0.0f);
            break;
        }
        }
        b2WorldTransform target = b2Body_GetTransform(rb.id);
        target.p = b2ToPos(physics::toB2(pos));
        target.q = b2MakeRot(angle);
        b2Body_SetTargetTransform(rb.id, target, ctx.dt, true);
    });
}

} // namespace nuts_bolts::game
