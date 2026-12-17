#include "Contest/ContestSystems.hpp"

#include <cmath>

#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigUtil.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

constexpr f32 TWO_PI = 6.28318530718f;

} // namespace

void MoveHazardSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const ContestClock& clock = GetContestClock(w);
    const f32 t = clock.isStarted != 0 ? clock.time + ctx.dt : 0.0f; // where to be after this step
    w.Query<KinematicPath, RigidBody>().Each([&](ecs::Entity, const KinematicPath& path,
                                                 const RigidBody& rb) {
        Vec2 pos = path.anchor;
        f32 angle = 0.0f;
        switch (path.type) {
        case PathType::Pendulum:
            angle = path.amplitude * std::sin(TWO_PI * t / path.period + path.phase);
            break;
        case PathType::Pusher:
            pos.x += path.amplitude * std::sin(TWO_PI * t / path.period + path.phase);
            break;
        case PathType::Sweeper: {
            const RingState& ring = ecs::GetSingleton<RingState>(w);
            angle = ring.sweepAngle +
                    (clock.isStarted != 0 ? GetSweepSpeed(GetActiveTuning(w).levels.ring, clock.time) * ctx.dt
                                          : 0.0f);
            break;
        }
        }
        b2WorldTransform target = b2Body_GetTransform(rb.id);
        target.p = b2ToPos(physics::ToB2(pos));
        target.q = b2MakeRot(angle);
        b2Body_SetTargetTransform(rb.id, target, ctx.dt, true);
    });
}

} // namespace nuts_bolts::game
