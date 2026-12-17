#include <cstddef>

#include "core/fixed_vector.hpp"
#include "core/rng.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "event/level_builder.hpp"
#include "event/rules/event_rule_table.hpp"
#include "event/rules/race.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_util.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

void buildHill(ecs::World& w, const Tuning&, u64 seed) {
    wall(w, -22.5f, -0.7f, 8.0f);
    platform(w, -22.0f, kHillSlopes[0].x, kHillSlopes[0].y);
    for (u32 i = 0; i + 1 < kHillSlopes.size(); i += 2) {
        ramp(w, kHillSlopes[i], kHillSlopes[i + 1]);
        // A rock roof over the slope: a balloon-and-thruster rig flew up the open hill and won
        // 56-63% of the climbs it entered; under the roof it has to climb like the rest.
        const Vec2 up{0.0f, kHillRoof + kPlatformHalfThickness * 2.0f};
        ramp(w, kHillSlopes[i] + up + Vec2{-1.0f, 0.0f}, kHillSlopes[i + 1] + up);
        const f32 landingEnd = i + 2 < kHillSlopes.size() ? kHillSlopes[i + 2].x : kHillSummitEnd;
        platform(w, kHillSlopes[i + 1].x, landingEnd, kHillSlopes[i + 1].y);
    }
    const f32 summit = kHillSlopes.back().y;
    wall(w, kHillSummitEnd + 0.5f, summit - 0.7f, summit + 8.0f);
    const HillTuning& h = activeTuning(w).hill;
    w.spawnWith(HillState{Pcg32(seed, 0x68696c6cull), h.firstBoulder});
    eventClock(w).killY = -10.0f;
}

SpawnPoint hillSpawn(ecs::World&, u8 slot) {
    return SpawnPoint{-18.0f + static_cast<f32>(slot) * 4.0f, 0.0f};
}

// The flat start, short of the first slope.
SpawnRoom hillRoom(ecs::World&) {
    return SpawnRoom{-22.0f, -1.0f};
}

// Rolls a boulder off the summit, downhill.
void rollBoulder(ecs::World& w, const HillTuning& h) {
    const ecs::Entity e = w.spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = b2Vec2{kHillSummitEnd - 2.0f, kHillSlopes.back().y + h.boulderRadius + 0.1f};
    bd.linearVelocity = b2Vec2{-h.boulderKick, 0.0f};
    bd.userData = physics::toUserData(e);
    const b2BodyId body = b2CreateBody(ecs::singleton<physics::PhysicsWorld>(w).id, &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.density = h.boulderDensity;
    sd.material.friction = h.boulderFriction;
    sd.material.restitution = h.boulderBounce; // hops down the slopes, so flying over is no way past
    const b2Circle circle{b2Vec2{0.0f, 0.0f}, h.boulderRadius};
    b2CreateCircleShape(body, &sd, &circle);
    w.add<RigidBody>(e, RigidBody{body});
    w.add<Pose>(e, physics::readPose(body));
    w.add<HitSource>(e, HitSource{activeTuning(w).hitScale.hazard});
    w.add<Boulder>(e, Boulder{0.0f});
}

void hillTick(ecs::World& w, const ecs::TickContext& ctx) {
    raceTick(w, ctx);
    const EventClock& clock = eventClock(w);
    if (clock.started == 0) {
        return;
    }
    const HillTuning& h = activeTuning(w).hill;
    HillState& hill = ecs::singleton<HillState>(w);
    if (clock.time >= hill.nextBoulder) {
        rollBoulder(w, h);
        hill.nextBoulder += h.boulderInterval + hill.rng.range(-h.boulderJitter, h.boulderJitter);
    }
    FixedVector<ecs::Entity, 16> gone;
    w.query<Boulder, Pose>().each([&](ecs::Entity e, Boulder& b, const Pose& p) {
        b.age += ctx.dt;
        if ((b.age > h.boulderLife || p.position.x < kHillSlopes[0].x + 0.5f) && !gone.full()) {
            gone.push_back(e);
        }
    });
    for (const ecs::Entity e : gone) {
        physics::destroyBodyEntity(w, e);
    }
}

void hillDescribe(const Contestant& c, char* out, std::size_t size) {
    raceDescribe(raceCourse(EventId::Hill), c, out, size);
}

} // namespace

constinit const EventRules kHillRules{
    .name = "HILL CLIMB",
    .intro = "First to the top wins. Boulders roll down, and every slope is steeper!",
    .build = &buildHill,
    .spawnPoint = &hillSpawn,
    .spawnRoom = &hillRoom,
    .respawnPoint = &raceRespawn,
    .tick = &hillTick,
    .onFall = &alwaysRespawn,
    .isOver = &raceOver,
    .before = &raceBefore,
    .describe = &hillDescribe,
};

} // namespace nuts_bolts::game
