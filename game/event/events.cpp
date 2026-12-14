#include "event/events.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstdio>

#include "core/fixed_vector.hpp"
#include "ecs/singleton.hpp"
#include "event/ghosts.hpp"
#include "physics/physics_components.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_spawn.hpp"
#include "rig/rig_systems.hpp"

namespace prosthetic::game {

namespace {

using physics::Pose;
using physics::RigidBody;

constexpr f32 kTwoPi = 6.28318530718f;
constexpr f32 kPlatformHalfThickness = 0.35f;
constexpr f32 kMinFlightSeconds = 1.2f; // shorter hops are not flights

const Tuning& tuningOf(ecs::World& w) {
    return ecs::singleton<ActiveTuning>(w).value;
}

void pushEvent(ecs::World& w, GameEventType type, u8 player, Vec2 at, u8 other = kNoPlayer) {
    pushGameEvent(w, GameEvent{type, player, at, other});
}

// ---- level building helpers ----

// The ice mutator caps the friction of everything the level is built from (not hazards or the ball).
f32 groundFriction(ecs::World& w, f32 friction) {
    if (eventClock(w).mutator != Mutator::Ice) {
        return friction;
    }
    return std::min(friction, tuningOf(w).mutators.iceFriction);
}

// A static box that is part of the level; tangentSpeed != 0 makes it a conveyor belt.
ecs::Entity levelBox(Arena& arena, Vec2 center, Vec2 half, f32 friction = 0.9f, f32 tangentSpeed = 0.0f,
                     f32 angle = 0.0f) {
    ecs::World& w = arena.world;
    const ecs::Entity e = w.spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.position = physics::toB2(center);
    bd.rotation = b2MakeRot(angle);
    bd.userData = physics::toUserData(e);
    const b2BodyId body = b2CreateBody(arena.physics.id(), &bd);
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.material.friction = groundFriction(w, friction);
    sd.material.tangentSpeed = tangentSpeed;
    const b2Polygon box = b2MakeBox(half.x, half.y);
    b2CreatePolygonShape(body, &sd, &box);
    w.add<RigidBody>(e, RigidBody{body});
    w.add<Pose>(e, physics::readPose(body));
    w.add<Terrain>(e);
    w.add<StaticBox>(e, StaticBox{half, angle});
    return e;
}

// Platform whose top surface is at y = top between x0 and x1 (the prototype's platform()).
ecs::Entity platform(Arena& arena, f32 x0, f32 x1, f32 top, f32 conveyor = 0.0f) {
    return levelBox(arena, Vec2{(x0 + x1) * 0.5f, top - kPlatformHalfThickness},
                    Vec2{(x1 - x0) * 0.5f, kPlatformHalfThickness}, 0.9f, conveyor);
}

// Slope whose top surface runs from (x0, y0) up to (x1, y1), resting on the platform below.
ecs::Entity ramp(Arena& arena, Vec2 from, Vec2 to) {
    const Vec2 d{to.x - from.x, to.y - from.y};
    const f32 length = std::sqrt(d.x * d.x + d.y * d.y);
    const Vec2 down{d.y / length * kPlatformHalfThickness, -d.x / length * kPlatformHalfThickness};
    return levelBox(arena, Vec2{(from.x + to.x) * 0.5f + down.x, (from.y + to.y) * 0.5f + down.y},
                    Vec2{length * 0.5f, kPlatformHalfThickness}, 0.9f, 0.0f, std::atan2(d.y, d.x));
}

ecs::Entity wall(Arena& arena, f32 x, f32 y0, f32 y1, f32 halfWidth = 0.5f) {
    return levelBox(arena, Vec2{x, (y0 + y1) * 0.5f}, Vec2{halfWidth, (y1 - y0) * 0.5f});
}

ecs::Entity kinematicBody(Arena& arena, Vec2 at, const KinematicPath& path) {
    ecs::World& w = arena.world;
    const ecs::Entity e = w.spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_kinematicBody;
    bd.position = physics::toB2(at);
    bd.userData = physics::toUserData(e);
    const b2BodyId body = b2CreateBody(arena.physics.id(), &bd);
    w.add<RigidBody>(e, RigidBody{body});
    w.add<Pose>(e, physics::readPose(body));
    w.add<KinematicPath>(e, path);
    return e;
}

void addBox(b2BodyId body, Vec2 half, Vec2 center, f32 friction, bool sensor) {
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.material.friction = friction;
    sd.isSensor = sensor;
    const b2Polygon box = b2MakeOffsetBox(half.x, half.y, physics::toB2(center), b2Rot_identity);
    b2CreatePolygonShape(body, &sd, &box);
}

void addCircle(b2BodyId body, f32 radius, Vec2 center, f32 friction) {
    b2ShapeDef sd = b2DefaultShapeDef();
    sd.material.friction = friction;
    const b2Circle circle{physics::toB2(center), radius};
    b2CreateCircleShape(body, &sd, &circle);
}

// Round, low-friction bob: rigs slide off instead of riding along. The rod is a sensor (drawn,
// never collides), or spiky rigs would hang on it.
void pendulum(Arena& arena, const PendulumTuning& h, const BridgeTuning& b) {
    const ecs::Entity e =
        kinematicBody(arena, Vec2{h.x, h.pivotY},
                      KinematicPath{PathKind::Pendulum, Vec2{h.x, h.pivotY}, h.amplitude, h.period, h.phase});
    const b2BodyId body = arena.world.get<RigidBody>(e)->id;
    addBox(body, Vec2{0.1f, h.length * 0.5f}, Vec2{0.0f, -h.length * 0.5f}, b.pendulumFriction, true);
    addCircle(body, b.pendulumBobRadius, Vec2{0.0f, -h.length}, b.pendulumFriction);
}

void pusher(Arena& arena, const PusherTuning& h) {
    const ecs::Entity e =
        kinematicBody(arena, Vec2{h.x, h.y},
                      KinematicPath{PathKind::Pusher, Vec2{h.x, h.y}, h.amplitude, h.period, h.phase});
    addBox(arena.world.get<RigidBody>(e)->id, Vec2{h.halfW, h.halfH}, Vec2{}, 0.6f, false);
}

// The hazards whose x lies in [x0, x1), right after that platform, so creation order (and with
// it the simulation) only depends on the layout.
void hazardsOn(Arena& arena, const BridgeTuning& b, f32 x0, f32 x1) {
    for (const PendulumTuning& h : b.pendulums) {
        if (h.x >= x0 && h.x < x1) {
            pendulum(arena, h, b);
        }
    }
    for (const PusherTuning& h : b.pushers) {
        if (h.x >= x0 && h.x < x1) {
            pusher(arena, h);
        }
    }
}

// ---- bridge ----

void buildBridge(Arena& arena, const Tuning& t, u64) {
    const BridgeTuning& b = t.levels.bridge;
    wall(arena, -10.5f, -0.7f, 6.0f);
    platform(arena, -10.0f, 22.0f, 0.0f);
    hazardsOn(arena, b, -10.0f, 22.0f);
    platform(arena, 24.5f, 28.0f, 0.0f);
    platform(arena, 28.0f, 39.0f, 0.0f, b.conveyorSpeed);
    platform(arena, 39.0f, 42.0f, 0.0f);
    platform(arena, 44.5f, 62.0f, 0.0f);
    hazardsOn(arena, b, 44.5f, 62.0f);
    // A slope up to the high section: a sheer 1.3 m step held every wheeled rig up for ten
    // seconds or more while thrusters just flew over it.
    ramp(arena, Vec2{59.4f, 0.0f}, Vec2{62.2f, 1.3f});
    platform(arena, 62.0f, 80.0f, 1.3f);
    hazardsOn(arena, b, 62.0f, 80.0f);
    platform(arena, 82.5f, 101.0f, 1.3f);
    platform(arena, 86.0f, 92.0f, 1.4f, b.finalConveyorSpeed);
    wall(arena, 101.5f, 0.6f, 8.0f);
    eventClock(arena.world).killY = -10.0f;
}

// Wider apart than the prototype's 2.4 m: rigs spawned overlapping break each other's parts.
SpawnPoint bridgeSpawn(ecs::World&, u8 slot) {
    return SpawnPoint{-7.0f + static_cast<f32>(slot) * 3.4f, 0.0f};
}

// From the back wall to short of the first pendulum's swing.
SpawnRoom bridgeRoom(ecs::World&) {
    return SpawnRoom{-10.0f, 9.0f};
}

// Races (bridge, hill): back to the last checkpoint reached.
SpawnPoint raceRespawn(ecs::World& w, const Contestant& c) {
    const RaceCourse course = raceCourse(eventClock(w).id);
    const Vec2 cp = course.checkpoints[std::min<u32>(c.checkpoint, course.count - 1u)];
    return SpawnPoint{cp.x + (static_cast<f32>(c.slot) - 1.5f) * 0.9f, cp.y};
}

void raceTick(ecs::World& w, const ecs::TickContext&) {
    EventClock& clock = eventClock(w);
    if (!eventLive(clock)) {
        return;
    }
    const RaceCourse course = raceCourse(clock.id);
    w.query<Contestant>().each([&](ecs::Entity, Contestant& c) {
        const Pose* pose = w.alive(c.rig) ? w.get<Pose>(c.rig) : nullptr;
        if (pose == nullptr) {
            return;
        }
        const Vec2 p = pose->position;
        c.progress = std::max(c.progress, p.x);
        for (u32 i = c.checkpoint + 1u; i < course.count; ++i) {
            if (p.x >= course.checkpoints[i].x - 2.0f && p.y > course.checkpoints[i].y - 1.0f) {
                c.checkpoint = static_cast<u8>(i);
            }
        }
        if (c.finished == 0 && p.x >= course.finishX) {
            c.finished = 1;
            c.finishTime = clock.time;
            c.finishPlace = ++clock.finishCount;
            if (clock.firstFinishTime < 0.0f) {
                clock.firstFinishTime = clock.time;
            }
            pushEvent(w, GameEventType::Finish, c.player, p, c.finishPlace);
        }
    });
}

bool alwaysRespawn(ecs::World&, Contestant&, u8) {
    return true;
}

bool raceOver(ecs::World& w) {
    bool all = true;
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) { all = all && c.finished != 0; });
    return all;
}

bool raceBefore(const Contestant& a, const Contestant& b) {
    if (a.finished != b.finished) {
        return a.finished != 0;
    }
    if (a.finished != 0) {
        return a.finishTime < b.finishTime;
    }
    return a.progress > b.progress;
}

void raceDescribe(const RaceCourse& course, const Contestant& c, char* out, std::size_t size) {
    if (c.finished != 0) {
        std::snprintf(out, size, "FINISHED #%u", static_cast<unsigned>(c.finishPlace));
        return;
    }
    const f32 start = course.checkpoints[0].x;
    const f32 pct = std::clamp((c.progress - start) / (course.finishX - start), 0.0f, 1.0f);
    std::snprintf(out, size, "%3.0f%%", static_cast<double>(pct * 100.0f));
}

void bridgeDescribe(const Contestant& c, char* out, std::size_t size) {
    raceDescribe(raceCourse(EventId::Bridge), c, out, size);
}

// ---- hill climb ----

void buildHill(Arena& arena, const Tuning&, u64 seed) {
    wall(arena, -22.5f, -0.7f, 8.0f);
    platform(arena, -22.0f, kHillSlopes[0].x, kHillSlopes[0].y);
    for (u32 i = 0; i + 1 < kHillSlopes.size(); i += 2) {
        ramp(arena, kHillSlopes[i], kHillSlopes[i + 1]);
        // A rock roof over the slope: a balloon-and-thruster rig flew up the open hill and won
        // 56-63% of the climbs it entered; under the roof it has to climb like the rest.
        const Vec2 up{0.0f, kHillRoof + kPlatformHalfThickness * 2.0f};
        ramp(arena, kHillSlopes[i] + up + Vec2{-1.0f, 0.0f}, kHillSlopes[i + 1] + up);
        const f32 landingEnd = i + 2 < kHillSlopes.size() ? kHillSlopes[i + 2].x : kHillSummitEnd;
        platform(arena, kHillSlopes[i + 1].x, landingEnd, kHillSlopes[i + 1].y);
    }
    const f32 summit = kHillSlopes.back().y;
    wall(arena, kHillSummitEnd + 0.5f, summit - 0.7f, summit + 8.0f);
    ecs::World& w = arena.world;
    const HillTuning& h = tuningOf(w).hill;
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
    w.add<HitSource>(e, HitSource{tuningOf(w).hitScale.hazard});
    w.add<Boulder>(e, Boulder{0.0f});
}

void hillTick(ecs::World& w, const ecs::TickContext& ctx) {
    raceTick(w, ctx);
    const EventClock& clock = eventClock(w);
    if (clock.started == 0) {
        return;
    }
    const HillTuning& h = tuningOf(w).hill;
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

// ---- ring ----

void setRingPlatform(ecs::World& w, RingState& ring, f32 half) {
    ring.half = half;
    const b2BodyId body = w.get<RigidBody>(ring.platform)->id;
    std::array<b2ShapeId, 4> shapes{};
    const int n = b2Body_GetShapes(body, shapes.data(), static_cast<int>(shapes.size()));
    for (int i = 0; i < n; ++i) {
        b2DestroyShape(shapes[static_cast<std::size_t>(i)], false);
    }
    addBox(body, Vec2{half, 0.5f}, Vec2{}, groundFriction(w, 0.9f), false);
    w.get<StaticBox>(ring.platform)->halfSize = Vec2{half, 0.5f};
}

void buildRing(Arena& arena, const Tuning& t, u64) {
    const RingTuning& r = t.levels.ring;
    const ecs::Entity plat = levelBox(arena, Vec2{0.0f, -0.5f}, Vec2{r.maxHalf, 0.5f});
    arena.world.spawnWith(RingState{plat, r.maxHalf, 0.0f});
    const ecs::Entity sweeper = kinematicBody(
        arena, Vec2{0.0f, r.hubY}, KinematicPath{PathKind::Sweeper, Vec2{0.0f, r.hubY}, 0.0f, 0.0f, 0.0f});
    addBox(arena.world.get<RigidBody>(sweeper)->id, Vec2{r.sweeperHalfLength, r.sweeperHalfThickness}, Vec2{},
           0.6f, false);
    eventClock(arena.world).killY = -8.0f;
}

SpawnPoint ringSpawn(ecs::World&, u8 slot) {
    constexpr std::array<f32, 4> kXs{-8.0f, 8.0f, -5.5f, 5.5f};
    return SpawnPoint{kXs[slot % kXs.size()], 0.0f};
}

SpawnRoom ringRoom(ecs::World& w) {
    const f32 half = ecs::singleton<RingState>(w).half - 0.3f;
    return SpawnRoom{-half, half};
}

SpawnPoint ringRespawn(ecs::World& w, const Contestant& c) {
    const f32 side = c.slot % 2 == 0 ? -1.0f : 1.0f;
    return SpawnPoint{side * std::max(2.5f, ecs::singleton<RingState>(w).half - 2.0f), 3.0f};
}

void ringTick(ecs::World& w, const ecs::TickContext& ctx) {
    const EventClock& clock = eventClock(w);
    const RingTuning& r = tuningOf(w).levels.ring;
    RingState& ring = ecs::singleton<RingState>(w);
    if (clock.started != 0) {
        ring.sweepAngle += sweepSpeed(r, clock.time) * ctx.dt;
    }
    const f32 half =
        std::max(r.minHalf, r.maxHalf - std::max(0.0f, clock.time - r.shrinkDelay) * r.shrinkRate);
    if (ring.half - half > 0.25f) {
        setRingPlatform(w, ring, half);
    }
}

bool ringFall(ecs::World& w, Contestant& c, u8 attacker) {
    if (c.lives > 0) {
        --c.lives;
    }
    if (attacker != kNoPlayer) {
        if (Contestant* a = findContestant(w, attacker)) {
            ++a->kos;
        }
    }
    if (c.lives > 0) {
        return true;
    }
    c.eliminatedOrder = ++eventClock(w).eliminations;
    return false;
}

bool ringOver(ecs::World& w) {
    u32 total = 0;
    u32 standing = 0;
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        ++total;
        standing += c.eliminated == 0 ? 1u : 0u;
    });
    return total > 1 && standing <= 1;
}

bool ringBefore(const Contestant& a, const Contestant& b) {
    if (a.eliminated != b.eliminated) {
        return a.eliminated == 0;
    }
    if (a.eliminated != 0) {
        return a.eliminatedOrder > b.eliminatedOrder; // out later = better
    }
    if (a.lives != b.lives) {
        return a.lives > b.lives;
    }
    return a.kos > b.kos;
}

void ringDescribe(const Contestant& c, char* out, std::size_t size) {
    if (c.eliminated != 0) {
        std::snprintf(out, size, "OUT  KO %u", static_cast<unsigned>(c.kos));
    } else {
        std::snprintf(out, size, "LIVES %u  KO %u", static_cast<unsigned>(c.lives),
                      static_cast<unsigned>(c.kos));
    }
}

// ---- sumo ----

constexpr f32 kLipHalfWidth = 0.2f;
constexpr f32 kLipSink =
    6.0f; // metres the lips drop per metre the ring narrows past minHalf (to below killY)

void buildSumo(Arena& arena, const Tuning& t, u64) {
    const SumoTuning& s = t.sumo;
    SumoState state{};
    state.half = s.halfWidth;
    state.floor = levelBox(arena, Vec2{0.0f, -0.5f}, Vec2{s.halfWidth, 0.5f}, s.friction);
    // The lip (tawara) at each edge: a rig has to be pushed over it, not just nudged.
    for (u32 i = 0; i < 2; ++i) {
        const f32 side = i == 0 ? -1.0f : 1.0f;
        state.lips[i] = levelBox(arena, Vec2{side * (s.halfWidth - kLipHalfWidth), s.lipHeight * 0.5f},
                                 Vec2{kLipHalfWidth, s.lipHeight * 0.5f}, s.friction);
        // Kinematic: when the ring shrinks the lips slide in (sumoLipSystem) and push whoever
        // stands there inwards, instead of jumping into them.
        b2Body_SetType(arena.world.get<RigidBody>(state.lips[i])->id, b2_kinematicBody);
    }
    arena.world.spawnWith(state);
    eventClock(arena.world).killY = -8.0f;
}

// The ring's half width at event time t: full until shrinkDelay, then narrowing to minHalf.
f32 sumoHalfAt(const SumoTuning& s, f32 t) {
    const f32 half = std::max(s.minHalf, s.halfWidth - std::max(0.0f, t - s.shrinkDelay) * s.shrinkRate);
    if (s.shrinkRate <= 0.0f || half > s.minHalf) {
        return half;
    }
    // Sudden death: suddenDeath seconds after it reached minHalf, it narrows on to finalHalf.
    const f32 atMin = s.shrinkDelay + (s.halfWidth - s.minHalf) / s.shrinkRate;
    const f32 late = t - atMin - s.suddenDeath;
    return late <= 0.0f ? s.minHalf : std::max(s.finalHalf, s.minHalf - late * s.shrinkRate);
}

// Narrows the ring floor (the lips slide in on their own, sumoLipSystem).
void setSumoRing(ecs::World& w, SumoState& sumo, f32 half) {
    const SumoTuning& s = tuningOf(w).sumo;
    sumo.half = half;
    const b2BodyId body = w.get<RigidBody>(sumo.floor)->id;
    std::array<b2ShapeId, 4> shapes{};
    const int n = b2Body_GetShapes(body, shapes.data(), static_cast<int>(shapes.size()));
    for (int i = 0; i < n; ++i) {
        b2DestroyShape(shapes[static_cast<std::size_t>(i)], false);
    }
    if (half > 0.0f) { // sudden death ends with no floor at all
        addBox(body, Vec2{half, 0.5f}, Vec2{}, groundFriction(w, s.friction), false);
    }
    w.get<StaticBox>(sumo.floor)->halfSize = Vec2{half, 0.5f};
}

SpawnPoint sumoSpawn(ecs::World&, u8 slot) {
    constexpr std::array<f32, 4> kXs{-6.5f, 6.5f, -2.2f, 2.2f};
    return SpawnPoint{kXs[slot % kXs.size()], 0.0f};
}

// Inside the lips.
SpawnRoom sumoRoom(ecs::World& w) {
    const f32 half = std::max(0.0f, ecs::singleton<SumoState>(w).half - 2.0f * kLipHalfWidth);
    return SpawnRoom{-half, half};
}

// Back where it started, pulled in if the ring has narrowed past that spot.
SpawnPoint sumoRespawn(ecs::World& w, const Contestant& c) {
    const SpawnPoint start = sumoSpawn(w, c.slot);
    const f32 room = std::max(0.5f, ecs::singleton<SumoState>(w).half - 1.2f);
    return SpawnPoint{std::clamp(start.x, -room, room), start.groundY};
}

void noTick(ecs::World&, const ecs::TickContext&) {}

void sumoTick(ecs::World& w, const ecs::TickContext&) {
    const SumoTuning& s = tuningOf(w).sumo;
    SumoState& sumo = ecs::singleton<SumoState>(w);
    const f32 target = sumoHalfAt(s, eventClock(w).time);
    // In 0.25 m steps (each one rebuilds the floor); a step lands exactly on minHalf and on finalHalf.
    const bool stop = target == s.minHalf || target == s.finalHalf;
    if (sumo.half - target > 0.25f || (stop && sumo.half > target)) {
        setSumoRing(w, sumo, target);
    }
    const f32 half = sumo.half;
    w.query<Contestant>().each([&](ecs::Entity, Contestant& c) {
        const physics::Pose* pose = w.alive(c.rig) ? w.get<physics::Pose>(c.rig) : nullptr;
        c.edgeRoom = pose != nullptr ? std::max(0.0f, half - std::fabs(pose->position.x)) : 0.0f;
    });
}

// Ring order, then whoever stands further from the edge: a time-up result is rarely a tie.
bool sumoBefore(const Contestant& a, const Contestant& b) {
    if (ringBefore(a, b) || ringBefore(b, a)) {
        return ringBefore(a, b);
    }
    return a.eliminated == 0 && a.edgeRoom > b.edgeRoom;
}

void sumoDescribe(const Contestant& c, char* out, std::size_t size) {
    ringDescribe(c, out, size);
}

// ---- heist ----

void resetBall(ecs::World& w, HeistState& h) {
    const HeistTuning& ht = tuningOf(w).levels.heist;
    const b2BodyId ball = w.get<RigidBody>(h.ball)->id;
    b2Body_SetTransform(ball, b2Vec2{0.0f, ht.ballSpawnY}, b2Rot_identity);
    b2Body_SetLinearVelocity(ball, b2Vec2{h.rng.range(-0.5f, 0.5f) * ht.ballResetKick, 0.0f});
    b2Body_SetAngularVelocity(ball, 0.0f);
    h.lastTouch = kNoPlayer;
}

void buildHeist(Arena& arena, const Tuning& t, u64 seed) {
    const HeistTuning& h = t.levels.heist;
    levelBox(arena, Vec2{0.0f, -0.5f}, Vec2{20.0f, 0.5f});
    levelBox(arena, Vec2{0.0f, 14.25f}, Vec2{20.0f, 0.25f});
    for (const f32 side : {-1.0f, 1.0f}) {
        wall(arena, side * 16.25f, h.goalTop, 14.0f, 0.25f);
        wall(arena, side * 19.75f, 0.0f, 14.0f, 0.25f);
        levelBox(arena, Vec2{side * 8.0f, 5.0f}, Vec2{2.2f, 0.2f});
    }
    ecs::World& w = arena.world;
    const ecs::Entity e = w.spawn();
    b2BodyDef bd = b2DefaultBodyDef();
    bd.type = b2_dynamicBody;
    bd.position = b2Vec2{0.0f, h.ballSpawnY};
    bd.linearDamping = h.ballLinearDamping;
    bd.angularDamping = h.ballAngularDamping;
    bd.userData = physics::toUserData(e);
    const b2BodyId body = b2CreateBody(arena.physics.id(), &bd);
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
    eventClock(w).killY = -10.0f;
}

SpawnPoint heistSpawn(ecs::World&, u8 slot) {
    constexpr std::array<f32, 4> kXs{-10.0f, 10.0f, -5.0f, 5.0f};
    return SpawnPoint{kXs[slot % kXs.size()], 0.0f};
}

// Short of both goal mouths.
SpawnRoom heistRoom(ecs::World& w) {
    const f32 line = tuningOf(w).levels.heist.goalLine - 2.0f;
    return SpawnRoom{-line, line};
}

SpawnPoint heistRespawn(ecs::World& w, const Contestant& c) {
    return heistSpawn(w, c.slot);
}

// The players touching the ball this step, as a bit mask.
u32 ballTouchers(ecs::World& w, b2BodyId ball) {
    std::array<b2ContactData, 16> contacts{};
    const int n = b2Body_GetContactData(ball, contacts.data(), static_cast<int>(contacts.size()));
    u32 mask = 0;
    for (int i = 0; i < n; ++i) {
        const b2ContactData& c = contacts[static_cast<std::size_t>(i)];
        if (c.manifold.pointCount == 0) {
            continue;
        }
        for (const b2ShapeId shape : {c.shapeIdA, c.shapeIdB}) {
            const ecs::Entity e = physics::entityOf(shape);
            const RigPart* part = w.alive(e) ? w.get<RigPart>(e) : nullptr;
            const Rig* rig = part != nullptr ? w.get<Rig>(part->owner) : nullptr;
            if (rig != nullptr && rig->player < kMaxContestants) {
                mask |= 1u << rig->player;
            }
        }
    }
    return mask;
}

void heistTick(ecs::World& w, const ecs::TickContext& ctx) {
    HeistState& h = ecs::singleton<HeistState>(w);
    const HeistTuning& ht = tuningOf(w).levels.heist;
    const EventClock& clock = eventClock(w);
    const b2BodyId ball = w.get<RigidBody>(h.ball)->id;
    if (h.resetTimer > 0.0f) {
        h.resetTimer -= ctx.dt;
        if (h.resetTimer <= 0.0f) {
            resetBall(w, h);
        }
        return;
    }
    const u8 toucher = pickToucher(ballTouchers(w, ball), h.lastTouch, h.rng);
    if (toucher != kNoPlayer) {
        h.lastTouch = toucher;
    }
    if (eventLive(clock)) {
        if (Contestant* holder = findContestant(w, h.lastTouch)) {
            holder->holdTime += ctx.dt;
        }
    }
    const Vec2 p = physics::toVec2(b2Body_GetPosition(ball));
    if (std::fabs(p.x) > ht.goalLine && p.y < ht.goalTop) {
        h.resetTimer = ht.goalResetSeconds;
        Contestant* scorer = eventLive(clock) ? findContestant(w, h.lastTouch) : nullptr;
        if (scorer != nullptr) {
            ++scorer->goals;
            pushEvent(w, GameEventType::Goal, scorer->player, p);
        } else {
            pushEvent(w, GameEventType::OwnGoal, kNoPlayer, p);
        }
    } else if (p.y < clock.killY) {
        resetBall(w, h);
    }
}

// Over when someone reaches goalsToWin (once the ball is back after the goal, so the moment
// is seen); otherwise the clock decides.
bool heistOver(ecs::World& w) {
    const f32 target = tuningOf(w).levels.heist.goalsToWin;
    if (target <= 0.0f || ecs::singleton<HeistState>(w).resetTimer > 0.0f) {
        return false;
    }
    bool won = false;
    w.query<Contestant>().each(
        [&](ecs::Entity, const Contestant& c) { won = won || static_cast<f32>(c.goals) >= target; });
    return won;
}

bool heistBefore(const Contestant& a, const Contestant& b) {
    if (a.goals != b.goals) {
        return a.goals > b.goals;
    }
    return a.holdTime > b.holdTime;
}

void heistDescribe(const Contestant& c, char* out, std::size_t size) {
    std::snprintf(out, size, "GOALS %u", static_cast<unsigned>(c.goals));
}

constexpr std::array<EventRules, kEventCount> kRules{{
    {"NARROW BRIDGE", "Race to the flag. Mind the pendulums, pushers and backward belts!", &buildBridge,
     &bridgeSpawn, &bridgeRoom, &raceRespawn, &raceTick, &alwaysRespawn, &raceOver, &raceBefore,
     &bridgeDescribe},
    {"SPIN RING", "Knock the others off. The arm spins faster and the ring shrinks!", &buildRing, &ringSpawn,
     &ringRoom, &ringRespawn, &ringTick, &ringFall, &ringOver, &ringBefore, &ringDescribe},
    {"CROWN HEIST", "Low-gravity football: the last rig to touch the crown scores. First to 3 wins!",
     &buildHeist, &heistSpawn, &heistRoom, &heistRespawn, &heistTick, &alwaysRespawn, &heistOver,
     &heistBefore, &heistDescribe},
    {"SUMO", "Push the others out of the ring. It shrinks, and out of lives is out!", &buildSumo, &sumoSpawn,
     &sumoRoom, &sumoRespawn, &sumoTick, &ringFall, &ringOver, &sumoBefore, &sumoDescribe},
    {"HILL CLIMB", "First to the top wins. Boulders roll down, and every slope is steeper!", &buildHill,
     &hillSpawn, &hillRoom, &raceRespawn, &hillTick, &alwaysRespawn, &raceOver, &raceBefore, &hillDescribe},
}};

const EventRules& rulesOf(ecs::World& w) {
    return eventRules(eventClock(w).id);
}

} // namespace

const EventRules& eventRules(EventId id) {
    return kRules[static_cast<u32>(id) % kEventCount];
}

EventClock& eventClock(ecs::World& w) {
    return ecs::singleton<EventClock>(w);
}

f32 sweepSpeed(const RingTuning& r, f32 time) {
    return r.sweepBaseSpeed + r.sweepSpeedGain * time;
}

namespace {

// Pushes overlapping rigs apart, keeping each inside room where it fits: every rig keeps its
// spawn order, and a pair closer than kSpawnGap moves apart by half the shortfall each.
void spreadRigs(ecs::World& w, SpawnRoom room) {
    constexpr f32 kSpawnGap = 0.3f;
    constexpr u32 kPasses = 32;
    struct Item {
        ecs::Entity rig;
        f32 left, right, shift;
        u8 slot;
    };
    FixedVector<Item, kMaxContestants> items;
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (!items.full()) {
            items.push_back(Item{c.rig, 1e9f, -1e9f, 0.0f, c.slot});
        }
    });
    w.query<RigPart, RigidBody>().each([&](ecs::Entity, const RigPart& part, const RigidBody& rb) {
        for (Item& it : items) {
            if (it.rig == part.owner) {
                const b2AABB box = b2Body_ComputeBounds(rb.id);
                it.left = std::min(it.left, box.lowerBound.x);
                it.right = std::max(it.right, box.upperBound.x);
            }
        }
    });
    std::sort(items.begin(), items.end(), [](const Item& a, const Item& b) {
        const f32 ca = a.left + a.right;
        const f32 cb = b.left + b.right;
        return ca != cb ? ca < cb : a.slot < b.slot;
    });
    for (u32 pass = 0; pass < kPasses; ++pass) {
        for (u32 i = 1; i < items.size(); ++i) {
            const f32 lack =
                kSpawnGap - (items[i].left + items[i].shift - items[i - 1].right - items[i - 1].shift);
            if (lack > 0.0f) {
                items[i - 1].shift -= lack * 0.5f;
                items[i].shift += lack * 0.5f;
            }
        }
        for (Item& it : items) {
            it.shift += std::max(0.0f, room.left - (it.left + it.shift));
            it.shift -= std::max(0.0f, it.right + it.shift - room.right);
        }
    }
    for (const Item& it : items) {
        if (it.shift == 0.0f) {
            continue;
        }
        w.query<RigPart, RigidBody, physics::Pose>().each(
            [&](ecs::Entity, const RigPart& part, const RigidBody& rb, physics::Pose& pose) {
                if (part.owner != it.rig) {
                    return;
                }
                const Vec2 at{pose.position.x + it.shift, pose.position.y};
                b2Body_SetTransform(rb.id, physics::toB2(at), b2Body_GetRotation(rb.id));
                pose = physics::readPose(rb.id);
            });
    }
}

} // namespace

std::array<u8, kMaxContestants> startSlots(u64 seed) {
    std::array<u8, kMaxContestants> slots{0, 1, 2, 3};
    Pcg32 rng(seed, 0x736c6f74ull); // "slot"
    for (u32 i = kMaxContestants - 1; i > 0; --i) {
        std::swap(slots[i], slots[rng.nextBelow(i + 1)]);
    }
    return slots;
}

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

Contestant* findContestant(ecs::World& w, u8 player) {
    Contestant* found = nullptr;
    w.query<Contestant>().each([&](ecs::Entity, Contestant& c) {
        if (c.player == player) {
            found = &c;
        }
    });
    return found;
}

std::unique_ptr<Arena> createEventArena(const Tuning& tuning, const EventSetup& setup) {
    f32 gravity = setup.id == EventId::Heist ? tuning.levels.heist.gravity : tuning.gravity;
    if (setup.mutator == Mutator::LowGravity) {
        gravity *= tuning.mutators.lowGravity;
    }
    auto arena = std::make_unique<Arena>(tuning, ArenaOptions{gravity});
    ecs::World& w = arena->world;
    w.spawnWith(EventClock{setup.id, 0, 0, 0, 0.0f, -1.0f, -10.0f, 0, setup.mutator});

    const EventRules& rules = eventRules(setup.id);
    rules.build(*arena, tuning, setup.seed);
    ecs::singleton<ArenaState>(w).killY = eventClock(w).killY;

    const u32 players = std::min(setup.players, kMaxContestants);
    const std::array<u8, kMaxContestants> slots = startSlots(setup.seed);
    for (u32 p = 0; p < players; ++p) {
        Contestant c{};
        c.design = setup.designs[p];
        c.player = static_cast<u8>(p);
        c.lives = static_cast<u8>(setup.id == EventId::Sumo ? tuning.sumo.lives : tuning.levels.ring.lives);
        c.slot = slots[p];
        const SpawnPoint at = rules.spawnPoint(w, c.slot);
        const ecs::Entity rig = spawnRig(w, c.design, c.player, Vec2{at.x, at.groundY}, at.groundY);
        c.rig = rig;
        w.spawnWith(c);
    }
    spreadRigs(w, rules.spawnRoom(w));

    ecs::Scheduler& s = arena->scheduler;
    s.add(ecs::Phase::PreSim, "hazardMotion", &hazardMotionSystem);
    s.add(ecs::Phase::PreSim, "sumoLips", &sumoLipSystem);
    if (setup.mutator == Mutator::Wind) {
        s.add(ecs::Phase::PreSim, "wind", &windSystem);
    }
    s.add(ecs::Phase::Rules, "eventRules", &eventRulesSystem);
    s.add(ecs::Phase::Rules, "eventLife", &eventLifeSystem);
    s.add(ecs::Phase::Rules, "ghosts", &ghostSystem);
    s.add(ecs::Phase::Rules, "eventClock", &eventClockSystem);
    return arena;
}

void startEvent(Arena& arena) {
    eventClock(arena.world).started = 1;
}

bool eventOver(Arena& arena) {
    return rulesOf(arena.world).isOver(arena.world);
}

bool eventEnded(Arena& arena) {
    return eventClock(arena.world).ended != 0;
}

f32 eventTimeLimit(const Tuning& t, const EventClock& clock) {
    if (clock.firstFinishTime < 0.0f) {
        return t.durations.event;
    }
    return std::min(t.durations.event, clock.firstFinishTime + t.durations.finishRush);
}

Ranking rankEvent(Arena& arena) {
    std::array<Contestant, kMaxContestants> all{};
    u32 n = 0;
    arena.world.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (n < all.size()) {
            all[n++] = c;
        }
    });
    std::sort(all.begin(), all.begin() + n,
              [](const Contestant& a, const Contestant& b) { return a.player < b.player; });
    const EventRules& rules = rulesOf(arena.world);
    std::stable_sort(all.begin(), all.begin() + n, rules.before);
    Ranking r;
    r.count = n;
    for (u32 i = 0; i < n; ++i) {
        r.order[i] = all[i].player;
        const bool tied = i > 0 && !rules.before(all[i - 1], all[i]);
        r.place[i] = tied ? r.place[i - 1] : static_cast<u8>(i);
    }
    return r;
}

// Before physics: the sumo lips glide to where the ring's edge will be after this step, so the
// solver pushes anyone standing there inwards during the step.
void sumoLipSystem(ecs::World& w, const ecs::TickContext& ctx) {
    w.query<SumoState>().each([&](ecs::Entity, const SumoState& sumo) {
        const EventClock& clock = eventClock(w);
        const SumoTuning& s = tuningOf(w).sumo;
        const f32 half = sumoHalfAt(s, clock.started != 0 ? clock.time + ctx.dt : 0.0f);
        for (u32 i = 0; i < 2; ++i) {
            const f32 side = i == 0 ? -1.0f : 1.0f;
            const b2BodyId body = w.get<RigidBody>(sumo.lips[i])->id;
            b2WorldTransform target = b2Body_GetTransform(body);
            // In sudden death the lips sink with the floor, so nothing is left to perch on.
            const f32 sink = std::max(0.0f, s.minHalf - half) * kLipSink;
            target.p = b2ToPos(
                physics::toB2(Vec2{side * std::max(0.0f, half - kLipHalfWidth), s.lipHeight * 0.5f - sink}));
            b2Body_SetTargetTransform(body, target, ctx.dt, true);
        }
    });
}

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
            angle = ring.sweepAngle +
                    (clock.started != 0 ? sweepSpeed(tuningOf(w).levels.ring, clock.time) * ctx.dt : 0.0f);
            break;
        }
        }
        b2WorldTransform target = b2Body_GetTransform(rb.id);
        target.p = b2ToPos(physics::toB2(pos));
        target.q = b2MakeRot(angle);
        b2Body_SetTargetTransform(rb.id, target, ctx.dt, true);
    });
}

void eventRulesSystem(ecs::World& w, const ecs::TickContext& ctx) {
    rulesOf(w).tick(w, ctx);
    w.query<Contestant>().each([&](ecs::Entity, Contestant& c) {
        if (const RigDesign* d = w.alive(c.rig) ? w.get<RigDesign>(c.rig) : nullptr) {
            c.design = d->blueprint;
        }
    });
}

namespace {

// A flight counts when the rig lands: falling out of the world is not flying.
void trackFlight(Contestant& c, const Rig& rig, f32 dt) {
    if (rig.grounded == 0) {
        c.airborne += dt;
        return;
    }
    if (c.airborne >= kMinFlightSeconds) {
        c.longestAir = std::max(c.longestAir, c.airborne);
    }
    c.airborne = 0.0f;
}

} // namespace

void eventLifeSystem(ecs::World& w, const ecs::TickContext& ctx) {
    const Tuning& t = tuningOf(w);
    const EventRules& rules = rulesOf(w);
    // Copied: falls and respawns below are structural changes.
    const bool live = eventLive(eventClock(w));
    const bool ended = eventClock(w).ended != 0;
    // Collect first: falls and respawns create and destroy entities.
    std::array<ecs::Entity, kMaxContestants> list{};
    u32 n = 0;
    w.query<Contestant>().each([&](ecs::Entity e, const Contestant&) {
        if (n < list.size()) {
            list[n++] = e;
        }
    });
    const u64 memoryTicks = static_cast<u64>(t.lastHitMemorySeconds * t.physics.tickHz);
    for (u32 i = 0; i < n; ++i) {
        Contestant& c = *w.get<Contestant>(list[i]);
        if (w.alive(c.rig)) {
            const Rig& rig = *w.get<Rig>(c.rig);
            if (rig.needsRespawn == 0) {
                if (live) {
                    trackFlight(c, rig, ctx.dt);
                }
                continue;
            }
            const u8 attacker = rig.lastHitBy != kNoPlayer && rig.lastHitBy != c.player &&
                                        ctx.tick - rig.lastHitTick <= memoryTicks
                                    ? rig.lastHitBy
                                    : kNoPlayer;
            const Vec2 at = w.get<Pose>(c.rig)->position;
            const u8 hitPart = rig.lastHitPart;
            destroyAssembly(w, c.rig);
            Contestant& fallen = *w.get<Contestant>(list[i]); // re-fetch after the structural change
            fallen.rig = ecs::Entity{};
            fallen.airborne = 0.0f;
            if (live) { // a tumble in the countdown or the outro costs nothing
                ++fallen.falls;
                u8 cause = kNoPart;
                if (Contestant* by = attacker != kNoPlayer ? findContestant(w, attacker) : nullptr) {
                    ++by->knockouts;
                    cause = w.alive(by->rig) ? hitPart : kTrapFall; // a ghost's trap, not its rig
                }
                pushGameEvent(w, GameEvent{GameEventType::Fall, fallen.player, at, attacker, cause});
            }
            const bool respawn = !live || rules.onFall(w, fallen, attacker);
            Contestant& after = *w.get<Contestant>(list[i]);
            if (respawn) {
                after.respawnTimer = t.respawnDelay;
            } else {
                after.eliminated = 1;
                pushEvent(w, GameEventType::Eliminated, after.player, at);
            }
            continue;
        }
        if (c.eliminated != 0 || ended) {
            continue;
        }
        c.respawnTimer -= ctx.dt;
        if (c.respawnTimer <= 0.0f) {
            const SpawnPoint at = rules.respawnPoint(w, c);
            const ecs::Entity rig = spawnRig(w, c.design, c.player, Vec2{at.x, at.groundY}, at.groundY);
            Contestant& back = *w.get<Contestant>(list[i]);
            back.rig = rig;
            pushEvent(w, GameEventType::Respawn, back.player, Vec2{at.x, at.groundY});
        }
    }
}

void eventClockSystem(ecs::World& w, const ecs::TickContext& ctx) {
    EventClock& clock = eventClock(w);
    if (clock.started == 0) {
        return;
    }
    clock.time += ctx.dt;
    if (clock.ended == 0 && (clock.time >= eventTimeLimit(tuningOf(w), clock) || rulesOf(w).isOver(w))) {
        clock.ended = 1;
    }
}

void windSystem(ecs::World& w, const ecs::TickContext&) {
    const EventClock& clock = eventClock(w);
    const MutatorTuning& m = tuningOf(w).mutators;
    if (clock.started == 0 || m.windPeriod <= 0.0f) {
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

} // namespace prosthetic::game
