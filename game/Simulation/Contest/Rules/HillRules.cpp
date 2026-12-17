#include <cstddef>

#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Contest/LevelBuilder.hpp"
#include "Contest/Rules/ContestRuleTable.hpp"
#include "Contest/Rules/RaceRules.hpp"
#include "Core/FixedVector.hpp"
#include "Core/Rng.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigComponents.hpp"
#include "Rig/RigUtil.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

void BuildHill(ecs::World& w, const Tuning&, u64 seed) {
    SpawnWall(w, -22.5f, -0.7f, 8.0f);
    SpawnPlatform(w, -22.0f, HILL_SLOPES[0].x, HILL_SLOPES[0].y);
    for (u32 i = 0; i + 1 < HILL_SLOPES.size(); i += 2) {
        SpawnRamp(w, HILL_SLOPES[i], HILL_SLOPES[i + 1]);
        // A rock roof over the slope: a balloon-and-thruster rig flew up the open hill and won
        // 56-63% of the climbs it entered; under the roof it has to climb like the rest.
        const Vec2 up{0.0f, HILL_ROOF + PLATFORM_HALF_THICKNESS * 2.0f};
        SpawnRamp(w, HILL_SLOPES[i] + up + Vec2{-1.0f, 0.0f}, HILL_SLOPES[i + 1] + up);
        const f32 landingEnd = i + 2 < HILL_SLOPES.size() ? HILL_SLOPES[i + 2].x : HILL_SUMMIT_END;
        SpawnPlatform(w, HILL_SLOPES[i + 1].x, landingEnd, HILL_SLOPES[i + 1].y);
    }
    const f32 summit = HILL_SLOPES.back().y;
    SpawnWall(w, HILL_SUMMIT_END + 0.5f, summit - 0.7f, summit + 8.0f);
    const HillTuning& h = GetActiveTuning(w).hill;
    w.SpawnWith(HillState{Pcg32(seed, 0x68696c6cull), h.firstBoulder});
    GetContestClock(w).killY = -10.0f;
}

SpawnPoint GetHillSpawnPoint(ecs::World&, u8 slot) {
    return SpawnPoint{-18.0f + static_cast<f32>(slot) * 4.0f, 0.0f};
}

// The flat start, short of the first slope.
SpawnRoom GetHillSpawnRoom(ecs::World&) {
    return SpawnRoom{-22.0f, -1.0f};
}

// Rolls a boulder off the summit, downhill.
void RollBoulder(ecs::World& w, const HillTuning& h) {
    const ecs::Entity e = w.Spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = b2Vec2{HILL_SUMMIT_END - 2.0f, HILL_SLOPES.back().y + h.boulderRadius + 0.1f};
    bd.linearVelocity = b2Vec2{-h.boulderKick, 0.0f};
    bd.userData = physics::ToUserData(e);
    const b2BodyId body = b2CreateBody(ecs::GetSingleton<physics::PhysicsWorld>(w).id, &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.density = h.boulderDensity;
    sd.material.friction = h.boulderFriction;
    sd.material.restitution = h.boulderBounce; // hops down the slopes, so flying over is no way past
    const b2Circle circle{b2Vec2{0.0f, 0.0f}, h.boulderRadius};
    b2CreateCircleShape(body, &sd, &circle);
    w.Add<RigidBody>(e, RigidBody{body});
    w.Add<Pose>(e, physics::ReadPose(body));
    w.Add<HitSource>(e, HitSource{GetActiveTuning(w).hitScale.hazard});
    w.Add<Boulder>(e, Boulder{0.0f});
}

void TickHill(ecs::World& w, const ecs::TickContext& ctx) {
    TickRace(w, ctx);
    const ContestClock& clock = GetContestClock(w);
    if (clock.isStarted == 0) {
        return;
    }
    const HillTuning& h = GetActiveTuning(w).hill;
    HillState& hill = ecs::GetSingleton<HillState>(w);
    if (clock.time >= hill.nextBoulderTime) {
        RollBoulder(w, h);
        hill.nextBoulderTime += h.boulderInterval + hill.rng.NextInRange(-h.boulderJitter, h.boulderJitter);
    }
    FixedVector<ecs::Entity, 16> gone;
    w.Query<Boulder, Pose>().Each([&](ecs::Entity e, Boulder& b, const Pose& p) {
        b.ageSeconds += ctx.dt;
        if ((b.ageSeconds > h.boulderLife || p.position.x < HILL_SLOPES[0].x + 0.5f) && !gone.IsFull()) {
            gone.push_back(e);
        }
    });
    for (const ecs::Entity e : gone) {
        physics::DestroyBodyEntity(w, e);
    }
}

void DescribeHill(const Contestant& c, char* out, std::size_t size) {
    DescribeRace(GetRaceCourse(ContestType::Hill), c, out, size);
}

} // namespace

constinit const ContestRules HILL_RULES{
    .name = "HILL CLIMB",
    .intro = "First to the top wins. Boulders roll down, and every slope is steeper!",
    .build = &BuildHill,
    .spawnPoint = &GetHillSpawnPoint,
    .spawnRoom = &GetHillSpawnRoom,
    .respawnPoint = &GetRaceRespawnPoint,
    .tick = &TickHill,
    .onFall = &AllowRespawn,
    .isOver = &IsRaceOver,
    .isAhead = &IsAheadInRace,
    .describe = &DescribeHill,
};

} // namespace nuts_bolts::game
