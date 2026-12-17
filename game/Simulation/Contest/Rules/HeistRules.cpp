#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdio>

#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Contest/LevelBuilder.hpp"
#include "Contest/Rules/ContestRuleTable.hpp"
#include "Core/Rng.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/GameEvents.hpp"
#include "Rig/RigComponents.hpp"
#include "Rig/RigUtil.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

void ResetBall(ecs::World& w, HeistState& h) {
    const HeistTuning& ht = GetActiveTuning(w).levels.heist;
    const b2BodyId ball = w.Get<RigidBody>(h.ball)->id;
    b2Body_SetTransform(ball, b2Vec2{0.0f, ht.ballSpawnY}, b2Rot_identity);
    b2Body_SetLinearVelocity(ball, b2Vec2{h.rng.NextInRange(-0.5f, 0.5f) * ht.ballResetKick, 0.0f});
    b2Body_SetAngularVelocity(ball, 0.0f);
    h.lastTouchPlayer = NO_PLAYER;
}

void BuildHeist(ecs::World& w, const Tuning& t, u64 seed) {
    const HeistTuning& h = t.levels.heist;
    SpawnLevelBox(w, Vec2{0.0f, -0.5f}, Vec2{20.0f, 0.5f});
    SpawnLevelBox(w, Vec2{0.0f, 14.25f}, Vec2{20.0f, 0.25f});
    for (const f32 side : {-1.0f, 1.0f}) {
        SpawnWall(w, side * 16.25f, h.goalTop, 14.0f, 0.25f);
        SpawnWall(w, side * 19.75f, 0.0f, 14.0f, 0.25f);
        SpawnLevelBox(w, Vec2{side * 8.0f, 5.0f}, Vec2{2.2f, 0.2f});
    }
    const ecs::Entity e = w.Spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = b2Vec2{0.0f, h.ballSpawnY};
    bd.linearDamping = h.ballLinearDamping;
    bd.angularDamping = h.ballAngularDamping;
    bd.userData = physics::ToUserData(e);
    const b2BodyId body = b2CreateBody(ecs::GetSingleton<physics::PhysicsWorld>(w).id, &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.density = h.ballDensity;
    sd.material.friction = h.ballFriction;
    sd.material.restitution = h.ballRestitution;
    const b2Circle circle{b2Vec2{0.0f, 0.0f}, h.ballRadius};
    b2CreateCircleShape(body, &sd, &circle);
    w.Add<RigidBody>(e, RigidBody{body});
    w.Add<Pose>(e, physics::ReadPose(body));
    w.Add<HitSource>(e, HitSource{t.hitScale.ball});
    w.Add<Ball>(e);
    w.SpawnWith(HeistState{e, Pcg32(seed, 0x6865697374ull), 0.0f, NO_PLAYER});
    GetContestClock(w).killY = -10.0f;
}

SpawnPoint GetHeistSpawnPoint(ecs::World&, u8 slot) {
    constexpr std::array<f32, 4> SPAWN_XS{-10.0f, 10.0f, -5.0f, 5.0f};
    return SpawnPoint{SPAWN_XS[slot % SPAWN_XS.size()], 0.0f};
}

// Short of both goal mouths.
SpawnRoom GetHeistSpawnRoom(ecs::World& w) {
    const f32 line = GetActiveTuning(w).levels.heist.goalLine - 2.0f;
    return SpawnRoom{-line, line};
}

SpawnPoint GetHeistRespawnPoint(ecs::World& w, const Contestant& c) {
    return GetHeistSpawnPoint(w, c.startSlotIndex);
}

// The players touching the ball this step, as a bit mask.
u32 FindBallTouchers(ecs::World& w, b2BodyId ball) {
    std::array<b2ContactData, 16> contacts{};
    const int n = b2Body_GetContactData(ball, contacts.data(), static_cast<int>(contacts.size()));
    u32 mask = 0;
    for (int i = 0; i < n; ++i) {
        const b2ContactData& c = contacts[static_cast<std::size_t>(i)];
        if (c.manifold.pointCount == 0) {
            continue;
        }
        for (const b2ShapeId shape : {c.shapeIdA, c.shapeIdB}) {
            const ecs::Entity e = physics::GetBodyEntity(shape);
            const RigPart* part = w.IsAlive(e) ? w.Get<RigPart>(e) : nullptr;
            const Rig* rig = part != nullptr ? w.Get<Rig>(part->owner) : nullptr;
            if (rig != nullptr && rig->player < MAX_CONTESTANTS) {
                mask |= 1u << rig->player;
            }
        }
    }
    return mask;
}

void TickHeist(ecs::World& w, const ecs::TickContext& ctx) {
    HeistState& h = ecs::GetSingleton<HeistState>(w);
    const HeistTuning& ht = GetActiveTuning(w).levels.heist;
    const ContestClock& clock = GetContestClock(w);
    const b2BodyId ball = w.Get<RigidBody>(h.ball)->id;
    if (h.resetTimer > 0.0f) {
        h.resetTimer -= ctx.dt;
        if (h.resetTimer <= 0.0f) {
            ResetBall(w, h);
        }
        return;
    }
    const u8 toucher = PickToucher(FindBallTouchers(w, ball), h.lastTouchPlayer, h.rng);
    if (toucher != NO_PLAYER) {
        h.lastTouchPlayer = toucher;
    }
    if (IsContestLive(clock)) {
        if (Contestant* holder = FindContestant(w, h.lastTouchPlayer)) {
            holder->holdTime += ctx.dt;
        }
    }
    const Vec2 p = physics::ToVec2(b2Body_GetPosition(ball));
    if (std::fabs(p.x) > ht.goalLine && p.y < ht.goalTop) {
        h.resetTimer = ht.goalResetSeconds;
        Contestant* scorer = IsContestLive(clock) ? FindContestant(w, h.lastTouchPlayer) : nullptr;
        if (scorer != nullptr) {
            ++scorer->goals;
            PushGameEvent(w, GameEvent{GameEventType::Goal, scorer->player, p});
        } else {
            PushGameEvent(w, GameEvent{GameEventType::OwnGoal, NO_PLAYER, p});
        }
    } else if (p.y < clock.killY) {
        ResetBall(w, h);
    }
}

// Over when someone reaches goalsToWin (once the ball is back after the goal, so the moment
// is seen); otherwise the clock decides.
bool IsHeistOver(ecs::World& w) {
    const f32 target = GetActiveTuning(w).levels.heist.goalsToWin;
    if (target <= 0.0f || ecs::GetSingleton<HeistState>(w).resetTimer > 0.0f) {
        return false;
    }
    bool hasWon = false;
    w.Query<Contestant>().Each(
        [&](ecs::Entity, const Contestant& c) { hasWon = hasWon || static_cast<f32>(c.goals) >= target; });
    return hasWon;
}

bool IsAheadInHeist(const Contestant& a, const Contestant& b) {
    if (a.goals != b.goals) {
        return a.goals > b.goals;
    }
    return a.holdTime > b.holdTime;
}

void DescribeHeist(const Contestant& c, char* out, std::size_t size) {
    std::snprintf(out, size, "GOALS %u", static_cast<unsigned>(c.goals));
}

} // namespace

u8 PickToucher(u32 touchMask, u8 holder, Pcg32& rng) {
    if (touchMask == 0) {
        return NO_PLAYER;
    }
    if (holder < MAX_CONTESTANTS && (touchMask & (1u << holder)) != 0) {
        return holder;
    }
    const u32 count = static_cast<u32>(std::popcount(touchMask));
    u32 pick = count == 1 ? 0 : rng.NextBelow(count);
    for (u8 p = 0; p < MAX_CONTESTANTS; ++p) {
        if ((touchMask & (1u << p)) != 0 && pick-- == 0) {
            return p;
        }
    }
    return NO_PLAYER;
}

constinit const ContestRules HEIST_RULES{
    .name = "CROWN HEIST",
    .intro = "Low-gravity football: the last rig to touch the crown scores. First to 3 wins!",
    .build = &BuildHeist,
    .spawnPoint = &GetHeistSpawnPoint,
    .spawnRoom = &GetHeistSpawnRoom,
    .respawnPoint = &GetHeistRespawnPoint,
    .tick = &TickHeist,
    .onFall = &AllowRespawn,
    .isOver = &IsHeistOver,
    .isAhead = &IsAheadInHeist,
    .describe = &DescribeHeist,
};

} // namespace nuts_bolts::game
