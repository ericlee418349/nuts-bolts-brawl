#include "event/event_systems.hpp"

#include <cmath>

#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_util.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

namespace {

using physics::RigidBody;

constexpr f32 kTwoPi = 6.28318530718f;

} // namespace

void applyWindSystem(ecs::World& w, const ecs::TickContext&) {
    const ContestClock& clock = getContestClock(w);
    const MutatorTuning& m = getActiveTuning(w).mutators;
    if (clock.isStarted == 0 || m.windPeriod <= 0.0f) {
        return;
    }
    // Starts calm at the whistle, so nobody is blown off before they can steer.
    const f32 accel = m.windAccel * std::sin(kTwoPi * clock.time / m.windPeriod);
    w.query<RigidBody>().each([&](ecs::Entity, const RigidBody& rb) {
        if (b2Body_GetType(rb.id) == b2_dynamicBody) {
            b2Body_ApplyForceToCenter(rb.id, b2Vec2{accel * b2Body_GetMass(rb.id), 0.0f}, true);
        }
    });
}

} // namespace nuts_bolts::game
