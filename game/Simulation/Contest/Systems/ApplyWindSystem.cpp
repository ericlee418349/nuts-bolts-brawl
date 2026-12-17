#include "Contest/ContestSystems.hpp"

#include <cmath>

#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigUtil.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

constexpr f32 TWO_PI = 6.28318530718f;

} // namespace

void ApplyWindSystem(ecs::World& w, const ecs::TickContext&) {
    const ContestClock& clock = GetContestClock(w);
    const MutatorTuning& m = GetActiveTuning(w).mutators;
    if (clock.isStarted == 0 || m.windPeriod <= 0.0f) {
        return;
    }
    // Starts calm at the whistle, so nobody is blown off before they can steer.
    const f32 accel = m.windAccel * std::sin(TWO_PI * clock.time / m.windPeriod);
    w.Query<RigidBody>().Each([&](ecs::Entity, const RigidBody& rb) {
        if (b2Body_GetType(rb.id) == b2_dynamicBody) {
            b2Body_ApplyForceToCenter(rb.id, b2Vec2{accel * b2Body_GetMass(rb.id), 0.0f}, true);
        }
    });
}

} // namespace nuts_bolts::game
