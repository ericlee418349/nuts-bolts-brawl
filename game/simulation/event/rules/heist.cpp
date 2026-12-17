#include <array>
#include <bit>
#include <cmath>
#include <cstddef>
#include <cstdio>

#include "core/rng.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "event/level_builder.hpp"
#include "event/rules/event_rule_table.hpp"
#include "physics/physics_systems.hpp"
#include "rig/game_events.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_util.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

namespace {

using physics::Pose;
using physics::RigidBody;

void resetBall(ecs::World& w, HeistState& h) {
    const HeistTuning& ht = getActiveTuning(w).levels.heist;
    const b2BodyId ball = w.get<RigidBody>(h.ball)->id;
    b2Body_SetTransform(ball, b2Vec2{0.0f, ht.ballSpawnY}, b2Rot_identity);
    b2Body_SetLinearVelocity(ball, b2Vec2{h.rng.nextInRange(-0.5f, 0.5f) * ht.ballResetKick, 0.0f});
    b2Body_SetAngularVelocity(ball, 0.0f);
    h.lastTouchPlayer = kNoPlayer;
}

void buildHeist(ecs::World& w, const Tuning& t, u64 seed) {
    const HeistTuning& h = t.levels.heist;
    spawnLevelBox(w, Vec2{0.0f, -0.5f}, Vec2{20.0f, 0.5f});
    spawnLevelBox(w, Vec2{0.0f, 14.25f}, Vec2{20.0f, 0.25f});
    for (const f32 side : {-1.0f, 1.0f}) {
        spawnWall(w, side * 16.25f, h.goalTop, 14.0f, 0.25f);
        spawnWall(w, side * 19.75f, 0.0f, 14.0f, 0.25f);
        spawnLevelBox(w, Vec2{side * 8.0f, 5.0f}, Vec2{2.2f, 0.2f});
    }
    const ecs::Entity e = w.spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = b2Vec2{0.0f, h.ballSpawnY};
    bd.linearDamping = h.ballLinearDamping;
    bd.angularDamping = h.ballAngularDamping;
    bd.userData = physics::toUserData(e);
    const b2BodyId body = b2CreateBody(ecs::getSingleton<physics::PhysicsWorld>(w).id, &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.density = h.ballDensity;
    sd.material.friction = h.ballFriction;
    sd.material.restitution = h.ballRestitution;
    const b2Circle circle{b2Vec2{0.0f, 0.0f}, h.ballRadius};
    b2CreateCircleShape(body, &sd, &circle);
    w.add<RigidBody>(e, RigidBody{body});
    w.add<Pose>(e, physics::readPose(body));
    w.add<HitSource>(e, HitSource{t.hitScale.ball});
    w.add<Ball>(e);
    w.spawnWith(HeistState{e, Pcg32(seed, 0x6865697374ull), 0.0f, kNoPlayer});
    getContestClock(w).killY = -10.0f;
}

SpawnPoint getHeistSpawnPoint(ecs::World&, u8 slot) {
    constexpr std::array<f32, 4> kSpawnXs{-10.0f, 10.0f, -5.0f, 5.0f};
    return SpawnPoint{kSpawnXs[slot % kSpawnXs.size()], 0.0f};
}

// Short of both goal mouths.
SpawnRoom getHeistSpawnRoom(ecs::World& w) {
    const f32 line = getActiveTuning(w).levels.heist.goalLine - 2.0f;
    return SpawnRoom{-line, line};
}

SpawnPoint getHeistRespawnPoint(ecs::World& w, const Contestant& c) {
    return getHeistSpawnPoint(w, c.startSlotIndex);
}

// The players touching the ball this step, as a bit mask.
u32 findBallTouchers(ecs::World& w, b2BodyId ball) {
    std::array<b2ContactData, 16> contacts{};
    const int n = b2Body_GetContactData(ball, contacts.data(), static_cast<int>(contacts.size()));
    u32 mask = 0;
    for (int i = 0; i < n; ++i) {
        const b2ContactData& c = contacts[static_cast<std::size_t>(i)];
        if (c.manifold.pointCount == 0) {
            continue;
        }
        for (const b2ShapeId shape : {c.shapeIdA, c.shapeIdB}) {
            const ecs::Entity e = physics::getBodyEntity(shape);
            const RigPart* part = w.isAlive(e) ? w.get<RigPart>(e) : nullptr;
            const Rig* rig = part != nullptr ? w.get<Rig>(part->owner) : nullptr;
            if (rig != nullptr && rig->player < kMaxContestants) {
                mask |= 1u << rig->player;
            }
        }
    }
    return mask;
}

void tickHeist(ecs::World& w, const ecs::TickContext& ctx) {
    HeistState& h = ecs::getSingleton<HeistState>(w);
    const HeistTuning& ht = getActiveTuning(w).levels.heist;
    const ContestClock& clock = getContestClock(w);
    const b2BodyId ball = w.get<RigidBody>(h.ball)->id;
    if (h.resetTimer > 0.0f) {
        h.resetTimer -= ctx.dt;
        if (h.resetTimer <= 0.0f) {
            resetBall(w, h);
        }
        return;
    }
    const u8 toucher = pickToucher(findBallTouchers(w, ball), h.lastTouchPlayer, h.rng);
    if (toucher != kNoPlayer) {
        h.lastTouchPlayer = toucher;
    }
    if (isContestLive(clock)) {
        if (Contestant* holder = findContestant(w, h.lastTouchPlayer)) {
            holder->holdTime += ctx.dt;
        }
    }
    const Vec2 p = physics::toVec2(b2Body_GetPosition(ball));
    if (std::fabs(p.x) > ht.goalLine && p.y < ht.goalTop) {
        h.resetTimer = ht.goalResetSeconds;
        Contestant* scorer = isContestLive(clock) ? findContestant(w, h.lastTouchPlayer) : nullptr;
        if (scorer != nullptr) {
            ++scorer->goals;
            pushGameEvent(w, GameEvent{GameEventType::Goal, scorer->player, p});
        } else {
            pushGameEvent(w, GameEvent{GameEventType::OwnGoal, kNoPlayer, p});
        }
    } else if (p.y < clock.killY) {
        resetBall(w, h);
    }
}

// Over when someone reaches goalsToWin (once the ball is back after the goal, so the moment
// is seen); otherwise the clock decides.
bool isHeistOver(ecs::World& w) {
    const f32 target = getActiveTuning(w).levels.heist.goalsToWin;
    if (target <= 0.0f || ecs::getSingleton<HeistState>(w).resetTimer > 0.0f) {
        return false;
    }
    bool hasWon = false;
    w.query<Contestant>().each(
        [&](ecs::Entity, const Contestant& c) { hasWon = hasWon || static_cast<f32>(c.goals) >= target; });
    return hasWon;
}

bool isAheadInHeist(const Contestant& a, const Contestant& b) {
    if (a.goals != b.goals) {
        return a.goals > b.goals;
    }
    return a.holdTime > b.holdTime;
}

void describeHeist(const Contestant& c, char* out, std::size_t size) {
    std::snprintf(out, size, "GOALS %u", static_cast<unsigned>(c.goals));
}

} // namespace

u8 pickToucher(u32 touchMask, u8 holder, Pcg32& rng) {
    if (touchMask == 0) {
        return kNoPlayer;
    }
    if (holder < kMaxContestants && (touchMask & (1u << holder)) != 0) {
        return holder;
    }
    const u32 count = static_cast<u32>(std::popcount(touchMask));
    u32 pick = count == 1 ? 0 : rng.nextBelow(count);
    for (u8 p = 0; p < kMaxContestants; ++p) {
        if ((touchMask & (1u << p)) != 0 && pick-- == 0) {
            return p;
        }
    }
    return kNoPlayer;
}

constinit const ContestRules kHeistRules{
    .name = "CROWN HEIST",
    .intro = "Low-gravity football: the last rig to touch the crown scores. First to 3 wins!",
    .build = &buildHeist,
    .spawnPoint = &getHeistSpawnPoint,
    .spawnRoom = &getHeistSpawnRoom,
    .respawnPoint = &getHeistRespawnPoint,
    .tick = &tickHeist,
    .onFall = &allowRespawn,
    .isOver = &isHeistOver,
    .isAhead = &isAheadInHeist,
    .describe = &describeHeist,
};

} // namespace nuts_bolts::game
