#include <box2d/box2d.h>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>

#include "arena/arena.hpp"
#include "arena/event_arena.hpp"
#include "blueprint/archetypes.hpp"
#include "blueprint/starter_blueprint.hpp"
#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "level/level_components.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_assembly.hpp"
#include "rig/rig_components.hpp"
#include "sandbox/sandbox_level.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

ContestSetup makeSetup(ContestType contest, u32 playerCount, bool hasStarters) {
    ContestSetup s;
    s.contest = contest;
    s.playerCount = playerCount;
    for (u32 p = 0; p < playerCount; ++p) {
        s.designs[p] = hasStarters ? createStarterBlueprint(p) : Blueprint{};
    }
    s.seed = 7;
    return s;
}

void runTicks(Arena& arena, u32 ticks, InputFrame input = {}) {
    std::array<InputFrame, 4> frames{};
    frames.fill(input);
    for (u32 i = 0; i < ticks; ++i) {
        arena.step(frames);
    }
}

// Moves a core-only rig (one body) to a point, at rest.
void teleport(Arena& arena, u8 player, Vec2 to) {
    Contestant* c = findContestant(arena.world, player);
    REQUIRE(c != nullptr);
    REQUIRE(arena.world.isAlive(c->rig));
    const b2BodyId body = arena.world.get<physics::RigidBody>(c->rig)->id;
    b2Body_SetTransform(body, physics::toB2(to), b2Rot_identity);
    b2Body_SetLinearVelocity(body, b2Vec2{0.0f, 0.0f});
    b2Body_SetAngularVelocity(body, 0.0f);
}

Vec2 getCorePosition(Arena& arena, u8 player) {
    Contestant* c = findContestant(arena.world, player);
    return arena.world.get<physics::Pose>(c->rig)->position;
}

bool hasEvent(Arena& arena, GameEventType type, u8 player) {
    for (const GameEvent& e : ecs::getSingleton<GameEvents>(arena.world).events) {
        if (e.type == type && e.player == player) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("contests: every contest builds and runs ten seconds with full rigs", "[game][contest]") {
    const Tuning t = createDefaultTuning();
    for (u32 id = 0; id < kContestCount; ++id) {
        auto arena = createContestArena(t, makeSetup(static_cast<ContestType>(id), 4, true));
        startContest(*arena);
        std::array<InputFrame, 4> frames{};
        for (u64 tick = 0; tick < 600; ++tick) {
            for (u32 p = 0; p < 4; ++p) {
                frames[p] = createScriptedDriveInput(tick, p);
            }
            arena->step(frames);
        }
        arena->world.query<physics::Pose>().each([](ecs::Entity, const physics::Pose& p) {
            REQUIRE(std::isfinite(p.position.x));
            REQUIRE(std::isfinite(p.position.y));
        });
        const Ranking r = rankContest(*arena);
        REQUIRE(r.count == 4);
        INFO(getContestRules(static_cast<ContestType>(id)).name);
        REQUIRE(getContestClock(arena->world).time > 9.9f);
    }
}

TEST_CASE("contests: the bridge conveyor carries a resting rig backwards", "[game][contest]") {
    auto arena = createContestArena(createDefaultTuning(), makeSetup(ContestType::Bridge, 1, false));
    teleport(*arena, 0, Vec2{34.0f, 0.6f});
    runTicks(*arena, 30);
    const f32 x0 = getCorePosition(*arena, 0).x;
    runTicks(*arena, 60);
    REQUIRE(getCorePosition(*arena, 0).x < x0 - 1.0f);
}

TEST_CASE("contests: a bare core rolls up to the bridge's high section", "[game][contest]") {
    auto arena = createContestArena(createDefaultTuning(), makeSetup(ContestType::Bridge, 1, false));
    startContest(*arena);
    teleport(*arena, 0, Vec2{58.5f, 0.6f});
    InputFrame right{};
    right.moveX = kAxisMax;
    runTicks(*arena, 3 * 60, right);
    // A sheer 1.3 m step held ground rigs up for ten seconds or more; the ramp takes two.
    REQUIRE(getCorePosition(*arena, 0).x > 63.0f);
    REQUIRE(getCorePosition(*arena, 0).y > 1.3f);
}

TEST_CASE("contests: crossing the bridge finish line places the rig", "[game][contest]") {
    auto arena = createContestArena(createDefaultTuning(), makeSetup(ContestType::Bridge, 2, false));
    startContest(*arena);
    teleport(*arena, 1, Vec2{93.0f, 2.0f});
    InputFrame right{};
    right.moveX = 127;
    bool hasSeenFinish = false;
    for (int i = 0; i < 180 && !hasSeenFinish; ++i) {
        runTicks(*arena, 1, right);
        hasSeenFinish = hasEvent(*arena, GameEventType::Finish, 1);
    }
    REQUIRE(hasSeenFinish);
    const Contestant& c = *findContestant(arena->world, 1);
    REQUIRE(c.isFinished == 1);
    REQUIRE(c.finishPlace == 1);
    REQUIRE(getContestClock(arena->world).firstFinishTime >= 0.0f);
    const Ranking r = rankContest(*arena);
    REQUIRE(r.order[0] == 1);             // finished beats further progress
    REQUIRE_FALSE(isContestOver(*arena)); // player 0 still racing
}

TEST_CASE("contests: hill boulders roll down from the summit and are cleared at the foot",
          "[game][contest]") {
    const Tuning t = createDefaultTuning();
    auto arena = createContestArena(t, makeSetup(ContestType::Hill, 1, false));
    startContest(*arena);
    auto boulders = [&] {
        u32 n = 0;
        f32 lowest = 1e9f;
        arena->world.query<Boulder, physics::Pose>().each(
            [&](ecs::Entity, const Boulder&, const physics::Pose& p) {
                ++n;
                lowest = std::min(lowest, p.position.x);
            });
        return std::pair{n, lowest};
    };
    REQUIRE(boulders().first == 0);
    runTicks(*arena, static_cast<u32>((t.hill.firstBoulder + 0.1f) * 60.0f));
    REQUIRE(boulders().first == 1);
    REQUIRE(boulders().second > kHillSlopes.back().x); // on the summit
    u32 most = 0;
    f32 lowest = 1e9f;
    for (int s = 0; s < 30; ++s) {
        runTicks(*arena, 60);
        most = std::max(most, boulders().first);
        lowest = std::min(lowest, boulders().second);
    }
    REQUIRE(lowest < kHillSlopes[1].x); // rolled all the way down the first slope
    // Gone at the foot or when old: never more than life / shortest gap on the hill at once.
    const f32 gap = t.hill.boulderInterval - t.hill.boulderJitter;
    REQUIRE(most <= static_cast<u32>(t.hill.boulderLife / gap) + 1u);
}

TEST_CASE("contests: crossing the hill's summit flag places the rig", "[game][contest]") {
    auto arena = createContestArena(createDefaultTuning(), makeSetup(ContestType::Hill, 2, false));
    startContest(*arena);
    teleport(*arena, 0, Vec2{kHillFinishX - 3.0f, kHillSlopes.back().y + 0.6f});
    InputFrame right{};
    right.moveX = kAxisMax;
    bool hasSeenFinish = false;
    for (int i = 0; i < 240 && !hasSeenFinish; ++i) {
        runTicks(*arena, 1, right);
        hasSeenFinish = hasEvent(*arena, GameEventType::Finish, 0);
    }
    REQUIRE(hasSeenFinish);
    REQUIRE(findContestant(arena->world, 0)->finishPlace == 1);
    REQUIRE(rankContest(*arena).order[0] == 0);
}

TEST_CASE("contests: a fall on the hill respawns at the last landing reached", "[game][contest]") {
    auto arena = createContestArena(createDefaultTuning(), makeSetup(ContestType::Hill, 1, false));
    startContest(*arena);
    findContestant(arena->world, 0)->checkpoint = 2;
    const SpawnPoint at =
        getContestRules(ContestType::Hill).respawnPoint(arena->world, *findContestant(arena->world, 0));
    REQUIRE(std::fabs(at.x - kHillCheckpoints[2].x) < 2.0f);
    REQUIRE(at.groundY == kHillCheckpoints[2].y);
}

TEST_CASE("contests: bridge ranking puts finishers first by time, then by progress", "[game][contest]") {
    const ContestRules& rules = getContestRules(ContestType::Bridge);
    Contestant a{}, b{}, c{};
    a.isFinished = 1;
    a.finishTime = 40.0f;
    b.isFinished = 1;
    b.finishTime = 35.0f;
    c.progress = 90.0f;
    REQUIRE(rules.isAhead(b, a));
    REQUIRE(rules.isAhead(a, c));
    Contestant d{};
    d.progress = 30.0f;
    REQUIRE(rules.isAhead(c, d));
    REQUIRE_FALSE(rules.isAhead(d, c));
}

TEST_CASE("contests: ring falls cost lives, credit the attacker and end with one standing",
          "[game][contest]") {
    const Tuning t = createDefaultTuning();
    auto arena = createContestArena(t, makeSetup(ContestType::Ring, 2, false));
    startContest(*arena);
    runTicks(*arena, 10);
    for (int life = 0; life < 3; ++life) {
        Contestant* c = findContestant(arena->world, 0);
        REQUIRE(arena->world.isAlive(c->rig));
        Rig* rig = arena->world.get<Rig>(c->rig);
        rig->lastHitBy = 1;
        rig->lastHitTick = arena->tick;
        teleport(*arena, 0, Vec2{0.0f, -20.0f});
        runTicks(*arena, 2);
        REQUIRE(findContestant(arena->world, 0)->lives == static_cast<u8>(2 - life));
        runTicks(*arena, static_cast<u32>(t.respawnDelay * 60.0f) + 5);
    }
    const Contestant& out = *findContestant(arena->world, 0);
    REQUIRE(out.isEliminated == 1);
    REQUIRE(out.eliminatedOrder == 1);
    REQUIRE_FALSE(arena->world.isAlive(out.rig));
    REQUIRE(findContestant(arena->world, 1)->ringKnockouts == 3);
    REQUIRE(findContestant(arena->world, 1)->knockouts == 3); // the awards' count, kept in every contest
    REQUIRE(isContestOver(*arena));
    const Ranking r = rankContest(*arena);
    REQUIRE(r.order[0] == 1);
    REQUIRE(r.order[1] == 0);
}

TEST_CASE("contests: a fall during the countdown respawns without costing a life", "[game][contest]") {
    auto arena = createContestArena(createDefaultTuning(), makeSetup(ContestType::Ring, 2, false));
    teleport(*arena, 0, Vec2{0.0f, -20.0f});
    runTicks(*arena, 120);
    const Contestant& c = *findContestant(arena->world, 0);
    REQUIRE(c.lives == 3);
    REQUIRE(arena->world.isAlive(c.rig));
}

TEST_CASE("contests: the contest ends itself when the time is up, and nothing scores after",
          "[game][contest]") {
    const Tuning t = createDefaultTuning();
    auto arena = createContestArena(t, makeSetup(ContestType::Heist, 2, false));
    startContest(*arena);
    runTicks(*arena, 1);
    REQUIRE_FALSE(hasContestEnded(*arena));
    getContestClock(arena->world).time = t.durations.event;
    runTicks(*arena, 1);
    REQUIRE(hasContestEnded(*arena));

    HeistState& h = ecs::getSingleton<HeistState>(arena->world);
    h.lastTouchPlayer = 1;
    b2Body_SetTransform(arena->world.get<physics::RigidBody>(h.ball)->id, b2Vec2{18.0f, 1.5f},
                        b2Rot_identity);
    runTicks(*arena, 1);
    REQUIRE(findContestant(arena->world, 1)->goals == 0);
    REQUIRE_FALSE(hasEvent(*arena, GameEventType::Goal, 1));
}

TEST_CASE("contests: a fall in the outro costs no life and counts no fall", "[game][contest]") {
    const Tuning t = createDefaultTuning();
    auto arena = createContestArena(t, makeSetup(ContestType::Ring, 2, false));
    startContest(*arena);
    getContestClock(arena->world).time = t.durations.event;
    runTicks(*arena, 1);
    REQUIRE(hasContestEnded(*arena));
    teleport(*arena, 0, Vec2{0.0f, -20.0f});
    runTicks(*arena, 2);
    const Contestant& c = *findContestant(arena->world, 0);
    REQUIRE(c.lives == static_cast<u8>(t.levels.ring.lives));
    REQUIRE(c.falls == 0);
    REQUIRE(c.isEliminated == 0);
}

TEST_CASE("contests: the first finish cuts the bridge to finishRush seconds", "[game][contest]") {
    const Tuning t = createDefaultTuning();
    ContestClock clock{};
    clock.firstFinishTime = -1.0f;
    REQUIRE(getContestTimeLimit(t, clock) == t.durations.event);
    clock.firstFinishTime = 5.0f;
    REQUIRE(getContestTimeLimit(t, clock) == 5.0f + t.durations.finishRush);
    clock.firstFinishTime = t.durations.event - 1.0f;
    REQUIRE(getContestTimeLimit(t, clock) == t.durations.event);
}

TEST_CASE("contests: an old hit earns no knockout", "[game][contest]") {
    const Tuning t = createDefaultTuning();
    auto arena = createContestArena(t, makeSetup(ContestType::Ring, 2, false));
    startContest(*arena);
    runTicks(*arena, static_cast<u32>(t.lastHitMemorySeconds * 60.0f) + 30);
    Rig* rig = arena->world.get<Rig>(findContestant(arena->world, 0)->rig);
    rig->lastHitBy = 1;
    rig->lastHitTick = 0; // long ago
    teleport(*arena, 0, Vec2{0.0f, -20.0f});
    runTicks(*arena, 2);
    REQUIRE(findContestant(arena->world, 1)->ringKnockouts == 0);
    REQUIRE(findContestant(arena->world, 1)->knockouts == 0);
    REQUIRE(findContestant(arena->world, 0)->lives == 2);
}

TEST_CASE("contests: a goal counts for the last toucher; an untouched ball scores nobody",
          "[game][contest]") {
    const Tuning t = createDefaultTuning();
    auto arena = createContestArena(t, makeSetup(ContestType::Heist, 3, false));
    startContest(*arena);
    HeistState& h = ecs::getSingleton<HeistState>(arena->world);
    const b2BodyId ball = arena->world.get<physics::RigidBody>(h.ball)->id;

    h.lastTouchPlayer = 2;
    b2Body_SetTransform(ball, b2Vec2{18.0f, 1.5f}, b2Rot_identity);
    runTicks(*arena, 1);
    REQUIRE(findContestant(arena->world, 2)->goals == 1);
    REQUIRE(hasEvent(*arena, GameEventType::Goal, 2));

    runTicks(*arena, static_cast<u32>(t.levels.heist.goalResetSeconds * 60.0f) + 2);
    const b2Vec2 back = b2Body_GetPosition(ball);
    REQUIRE(std::fabs(back.x) < 1.0f);
    REQUIRE(ecs::getSingleton<HeistState>(arena->world).lastTouchPlayer == kNoPlayer);

    b2Body_SetTransform(ball, b2Vec2{-18.0f, 1.5f}, b2Rot_identity);
    runTicks(*arena, 1);
    REQUIRE(hasEvent(*arena, GameEventType::OwnGoal, kNoPlayer));
    u32 goals = 0;
    for (u8 p = 0; p < 3; ++p) {
        goals += findContestant(arena->world, p)->goals;
    }
    REQUIRE(goals == 1);
    REQUIRE(rankContest(*arena).order[0] == 2);
}

TEST_CASE("contests: tied contestants share the better place", "[game][contest]") {
    auto arena = createContestArena(createDefaultTuning(), makeSetup(ContestType::Heist, 4, false));
    startContest(*arena);
    Ranking r = rankContest(*arena);
    REQUIRE(r.count == 4);
    REQUIRE(r.place == std::array<u8, kMaxContestants>{0, 0, 0, 0}); // 0:0, nobody scored
    findContestant(arena->world, 2)->goals = 1;
    findContestant(arena->world, 3)->goals = 1;
    r = rankContest(*arena);
    REQUIRE(r.order == std::array<u8, kMaxContestants>{2, 3, 0, 1});
    REQUIRE(r.place == std::array<u8, kMaxContestants>{0, 0, 2, 2});
}

TEST_CASE("contests: a broken part leaves the contestant's design and stays gone after respawn",
          "[game][contest]") {
    Tuning t = createDefaultTuning();
    t.autoPickupDelay = 1e6f; // the respawned rig would take its part back where it fell
    auto arena = createContestArena(t, makeSetup(ContestType::Bridge, 1, true));
    runTicks(*arena, 10);
    Contestant* c = findContestant(arena->world, 0);
    const u8 before = c->design.count;
    ecs::Entity part{};
    arena->world.query<RigPart>(ecs::Without<Debris>{}).each([&](ecs::Entity e, const RigPart& p) {
        if (p.node == 0) {
            part = e;
        }
    });
    REQUIRE_FALSE(part.isNull());
    detachPart(arena->world, part);
    runTicks(*arena, 1);
    REQUIRE(findContestant(arena->world, 0)->design.count == before - 1);
    teleport(*arena, 0, Vec2{0.0f, -20.0f});
    runTicks(*arena, 200);
    c = findContestant(arena->world, 0);
    REQUIRE(arena->world.isAlive(c->rig));
    REQUIRE(arena->world.get<RigDesign>(c->rig)->blueprint.count == before - 1);
}

TEST_CASE("contests: the same inputs replay to the same state", "[game][contest][determinism]") {
    for (u32 id = 0; id < kContestCount; ++id) {
        u64 hashes[2] = {};
        for (u64& out : hashes) {
            auto arena =
                createContestArena(createDefaultTuning(), makeSetup(static_cast<ContestType>(id), 4, true));
            startContest(*arena);
            std::array<InputFrame, 4> frames{};
            for (u64 tick = 0; tick < 360; ++tick) {
                for (u32 p = 0; p < 4; ++p) {
                    frames[p] = createScriptedDriveInput(tick, p);
                }
                arena->step(frames);
            }
            out = arena->computeStateHash();
        }
        REQUIRE(hashes[0] == hashes[1]);
    }
}

TEST_CASE("contests: sumo with one life is one fall and out, last rig in the ring wins", "[game][contest]") {
    Tuning t = createDefaultTuning();
    t.sumo.lives = 1;
    auto arena = createContestArena(t, makeSetup(ContestType::Sumo, 3, false));
    startContest(*arena);
    runTicks(*arena, 10);
    REQUIRE_FALSE(isContestOver(*arena));
    Rig* rig = arena->world.get<Rig>(findContestant(arena->world, 0)->rig);
    rig->lastHitBy = 2;
    rig->lastHitTick = arena->tick;
    teleport(*arena, 0, Vec2{0.0f, -20.0f});
    runTicks(*arena, static_cast<u32>(t.respawnDelay * 60.0f) + 10);
    REQUIRE(findContestant(arena->world, 0)->isEliminated == 1);
    REQUIRE_FALSE(arena->world.isAlive(findContestant(arena->world, 0)->rig));
    REQUIRE(findContestant(arena->world, 2)->ringKnockouts == 1);
    REQUIRE_FALSE(isContestOver(*arena));
    teleport(*arena, 1, Vec2{t.sumo.halfWidth + 3.0f, -20.0f});
    runTicks(*arena, 5);
    REQUIRE(isContestOver(*arena));
    const Ranking r = rankContest(*arena);
    REQUIRE(r.order[0] == 2);
    REQUIRE(r.order[1] == 1);
    REQUIRE(r.order[2] == 0);
}

TEST_CASE("contests: a rig standing on the sumo ring stays in", "[game][contest]") {
    auto arena = createContestArena(createDefaultTuning(), makeSetup(ContestType::Sumo, 4, true));
    startContest(*arena);
    runTicks(*arena, 300);
    arena->world.query<Contestant>().each(
        [](ecs::Entity, const Contestant& c) { REQUIRE(c.isEliminated == 0); });
}

TEST_CASE("contests: low gravity lets the same jump go higher", "[game][contest]") {
    const Tuning t = createDefaultTuning();
    auto peak = [&](Mutator m) {
        ContestSetup s = makeSetup(ContestType::Sumo, 1, false);
        s.mutator = m;
        auto arena = createContestArena(t, s);
        startContest(*arena);
        runTicks(*arena, 60);
        REQUIRE(getContestClock(arena->world).mutator == m);
        const f32 ground = getCorePosition(*arena, 0).y;
        f32 top = ground;
        std::array<InputFrame, 4> frames{};
        frames[0].buttons = kButtonJump;
        for (int i = 0; i < 90; ++i) {
            arena->step(frames);
            frames[0].buttons = 0;
            top = std::max(top, getCorePosition(*arena, 0).y);
        }
        return top - ground;
    };
    const f32 normal = peak(Mutator::None);
    const f32 low = peak(Mutator::LowGravity);
    REQUIRE(normal > 0.3f);
    REQUIRE(low > normal * 1.5f);
}

TEST_CASE("contests: ice makes the whole level slippery", "[game][contest]") {
    const Tuning t = createDefaultTuning();
    auto mostGrip = [&](Mutator m) {
        ContestSetup s = makeSetup(ContestType::Bridge, 1, false);
        s.mutator = m;
        auto arena = createContestArena(t, s);
        ecs::World& w = arena->world;
        f32 most = 0.0f;
        w.query<physics::RigidBody>().each([&](ecs::Entity e, const physics::RigidBody& rb) {
            if (!w.has<StaticBox>(e)) {
                return;
            }
            std::array<b2ShapeId, 4> shapes{};
            const int n = b2Body_GetShapes(rb.id, shapes.data(), static_cast<int>(shapes.size()));
            for (int i = 0; i < n; ++i) {
                most = std::max(most, b2Shape_GetFriction(shapes[static_cast<u32>(i)]));
            }
        });
        return most;
    };
    REQUIRE(mostGrip(Mutator::None) > 0.5f);
    REQUIRE(mostGrip(Mutator::Ice) <= t.mutators.iceFriction);
}

TEST_CASE("contests: strong wind blows an idle rig along", "[game][contest]") {
    auto drift = [](Mutator m) {
        ContestSetup s = makeSetup(ContestType::Sumo, 1, false);
        s.mutator = m;
        auto arena = createContestArena(createDefaultTuning(), s);
        startContest(*arena);
        runTicks(*arena, 30);
        const f32 x0 = getCorePosition(*arena, 0).x;
        runTicks(*arena, 60);
        return getCorePosition(*arena, 0).x - x0;
    };
    REQUIRE(std::fabs(drift(Mutator::None)) < 0.2f);
    REQUIRE(drift(Mutator::Wind) > 0.5f); // the first gust blows towards +x, into the ring
}

TEST_CASE("contests: start slots are a seeded shuffle, not the seat order", "[game][contest][fairness]") {
    const Tuning t = createDefaultTuning();
    std::array<std::array<u32, kMaxContestants>, kMaxContestants> slotCount{}; // [seat][slot]
    for (u64 seed = 1; seed <= 64; ++seed) {
        ContestSetup s = makeSetup(ContestType::Bridge, 4, false);
        s.seed = seed;
        auto arena = createContestArena(t, s);
        std::array<u8, kMaxContestants> seen{};
        for (u8 p = 0; p < 4; ++p) {
            const Contestant* c = findContestant(arena->world, p);
            REQUIRE(c->startSlotIndex < kMaxContestants);
            ++seen[c->startSlotIndex];
            ++slotCount[p][c->startSlotIndex];
            // The rig stands on its slot's spawn point.
            REQUIRE(std::fabs(
                        getCorePosition(*arena, p).x -
                        getContestRules(ContestType::Bridge).spawnPoint(arena->world, c->startSlotIndex).x) <
                    0.5f);
        }
        REQUIRE(seen == std::array<u8, kMaxContestants>{1, 1, 1, 1}); // a permutation
    }
    // Every seat starts from every slot some of the time.
    for (u32 p = 0; p < kMaxContestants; ++p) {
        for (u32 slot = 0; slot < kMaxContestants; ++slot) {
            REQUIRE(slotCount[p][slot] >= 6);
        }
    }
}

TEST_CASE("contests: the same seed gives the same start slots", "[game][contest][fairness]") {
    const Tuning t = createDefaultTuning();
    auto a = createContestArena(t, makeSetup(ContestType::Sumo, 4, false));
    auto b = createContestArena(t, makeSetup(ContestType::Sumo, 4, false));
    for (u8 p = 0; p < 4; ++p) {
        REQUIRE(findContestant(a->world, p)->startSlotIndex == findContestant(b->world, p)->startSlotIndex);
    }
}

TEST_CASE("contests: a contested crown stays with its holder, else goes to a random toucher",
          "[game][contest][fairness]") {
    Pcg32 rng(5, 9);
    REQUIRE(pickToucher(0u, 2, rng) == kNoPlayer);
    REQUIRE(pickToucher(1u << 3, kNoPlayer, rng) == 3);
    REQUIRE(pickToucher((1u << 0) | (1u << 2), 2, rng) == 2); // the holder keeps it
    std::array<u32, kMaxContestants> wins{};
    for (u32 i = 0; i < 400; ++i) {
        ++wins[pickToucher((1u << 0) | (1u << 1) | (1u << 3), kNoPlayer, rng)];
    }
    REQUIRE(wins[2] == 0);
    for (const u32 p : {0u, 1u, 3u}) {
        REQUIRE(wins[p] > 80); // about a third each, never the lowest seat by rule
    }
}

TEST_CASE("contests: a sumo fall costs a life and comes back while lives last", "[game][contest]") {
    const Tuning t = createDefaultTuning();
    REQUIRE(t.sumo.lives >= 2);
    auto arena = createContestArena(t, makeSetup(ContestType::Sumo, 3, false));
    startContest(*arena);
    runTicks(*arena, 10);
    teleport(*arena, 0, Vec2{0.0f, -20.0f});
    runTicks(*arena, static_cast<u32>(t.respawnDelay * 60.0f) + 10);
    const Contestant* c = findContestant(arena->world, 0);
    REQUIRE(c->isEliminated == 0);
    REQUIRE(c->lives == static_cast<u8>(t.sumo.lives) - 1);
    REQUIRE(arena->world.isAlive(c->rig));
}

TEST_CASE("contests: at time up, the sumo rig nearer the middle places first", "[game][contest][fairness]") {
    const Tuning t = createDefaultTuning();
    auto arena = createContestArena(t, makeSetup(ContestType::Sumo, 2, false));
    startContest(*arena);
    teleport(*arena, 0, Vec2{t.sumo.halfWidth - 1.0f, 0.6f});
    teleport(*arena, 1, Vec2{0.5f, 0.6f});
    runTicks(*arena, 2);
    const Ranking r = rankContest(*arena);
    REQUIRE(r.order[0] == 1);
    REQUIRE(r.place == std::array<u8, kMaxContestants>{0, 1, 0, 0});
}

TEST_CASE("contests: level heist goals go to the rig that held the crown longer",
          "[game][contest][fairness]") {
    auto arena = createContestArena(createDefaultTuning(), makeSetup(ContestType::Heist, 3, false));
    startContest(*arena);
    HeistState& h = ecs::getSingleton<HeistState>(arena->world);
    h.lastTouchPlayer = 2;
    runTicks(*arena, 30);
    REQUIRE(findContestant(arena->world, 2)->holdTime > 0.4f);
    REQUIRE(findContestant(arena->world, 0)->holdTime == 0.0f);
    const Ranking r = rankContest(*arena);
    REQUIRE(r.order[0] == 2);
    REQUIRE(r.place[0] == 0);
    REQUIRE(r.place[1] == 1); // 0:0 on goals, but seat 2 held it
}

namespace {

// Left and right edge of every body of a rig, from Box2D's shape bounds.
std::array<f32, 2> measureRigSpan(Arena& arena, ecs::Entity core) {
    std::array<f32, 2> span{1e9f, -1e9f};
    arena.world.query<RigPart, physics::RigidBody>().each(
        [&](ecs::Entity, const RigPart& part, const physics::RigidBody& rb) {
            if (part.owner != core) {
                return;
            }
            const b2AABB box = b2Body_ComputeBounds(rb.id);
            span[0] = std::min(span[0], box.lowerBound.x);
            span[1] = std::max(span[1], box.upperBound.x);
        });
    return span;
}

} // namespace

TEST_CASE("contests: four of the widest designs start apart, with room between them", "[game][contest]") {
    const Tuning t = createDefaultTuning();
    for (const Archetype& a : createBuiltinArchetypes()) {
        for (u32 id = 0; id < kContestCount; ++id) {
            ContestSetup s;
            s.contest = static_cast<ContestType>(id);
            s.playerCount = 4;
            s.designs.fill(a.blueprint);
            s.seed = 3;
            auto arena = createContestArena(t, s);
            std::array<std::array<f32, 2>, 4> spans{};
            for (u8 p = 0; p < 4; ++p) {
                spans[p] = measureRigSpan(*arena, findContestant(arena->world, p)->rig);
            }
            std::sort(spans.begin(), spans.end());
            const SpawnRoom room = getContestRules(s.contest).spawnRoom(arena->world);
            INFO(a.name << " room in " << getContestRules(s.contest).name);
            CHECK(spans[0][0] >= room.leftWall - 0.01f);
            CHECK(spans[3][1] <= room.rightWall + 0.01f);
            for (u32 i = 1; i < 4; ++i) {
                INFO(a.name << " in " << getContestRules(s.contest).name);
                CHECK(spans[i][0] - spans[i - 1][1] > 0.1f);
            }
        }
    }
}

TEST_CASE("contests: the sumo ring narrows to its minimum, lips and respawns follow", "[game][contest]") {
    const Tuning t = createDefaultTuning();
    auto arena = createContestArena(t, makeSetup(ContestType::Sumo, 2, false));
    startContest(*arena);
    ecs::World& w = arena->world;
    REQUIRE(ecs::getSingleton<SumoState>(w).halfWidth == t.sumo.halfWidth);
    const f32 seconds = t.sumo.shrinkDelay + (t.sumo.halfWidth - t.sumo.minHalf) / t.sumo.shrinkRate + 1.0f;
    for (u32 i = 0; i < static_cast<u32>(seconds * t.physics.tickHz) && !hasContestEnded(*arena); ++i) {
        teleport(*arena, 0, Vec2{-0.5f, 0.6f}); // two core-only rigs kept apart in the middle
        teleport(*arena, 1, Vec2{0.5f, 0.6f});
        runTicks(*arena, 1);
    }
    const SumoState& sumo = ecs::getSingleton<SumoState>(w);
    REQUIRE(sumo.halfWidth == t.sumo.minHalf);
    REQUIRE(w.get<StaticBox>(sumo.floor)->halfSize.x == t.sumo.minHalf); // what the view draws
    const Vec2 rightLip = w.get<physics::Pose>(sumo.lips[1])->position;
    REQUIRE(rightLip.x < t.sumo.minHalf);
    REQUIRE(rightLip.x > t.sumo.minHalf - 0.5f);
    const SpawnPoint back = getContestRules(ContestType::Sumo).respawnPoint(w, *findContestant(w, 1));
    REQUIRE(std::fabs(back.x) < t.sumo.minHalf - 0.5f);
}

TEST_CASE("contests: a sumo stand-off ends in sudden death before time up", "[game][contest]") {
    const Tuning t = createDefaultTuning();
    auto arena = createContestArena(t, makeSetup(ContestType::Sumo, 2, false));
    startContest(*arena);
    ecs::World& w = arena->world;
    const f32 atMin = t.sumo.shrinkDelay + (t.sumo.halfWidth - t.sumo.minHalf) / t.sumo.shrinkRate;
    const f32 gone = atMin + t.sumo.suddenDeath + (t.sumo.minHalf - t.sumo.finalHalf) / t.sumo.shrinkRate;
    REQUIRE(gone + t.respawnDelay + 4.0f < t.durations.event);
    // Two core-only rigs kept apart in the middle until the ring is gone, then left alone.
    while (getContestClock(w).time < gone + 0.1f && !hasContestEnded(*arena)) {
        teleport(*arena, 0, Vec2{-0.3f, 0.6f});
        teleport(*arena, 1, Vec2{0.3f, 0.6f});
        runTicks(*arena, 1);
    }
    const SumoState& sumo = ecs::getSingleton<SumoState>(w);
    REQUIRE(sumo.halfWidth == t.sumo.finalHalf);
    REQUIRE(b2Body_GetShapeCount(w.get<physics::RigidBody>(sumo.floor)->id) == 0);      // no floor left
    REQUIRE(w.get<physics::Pose>(sumo.lips[1])->position.y < getContestClock(w).killY); // nothing to perch on
    for (u32 i = 0;
         i < static_cast<u32>((t.respawnDelay + 4.0f) * t.physics.tickHz) && !hasContestEnded(*arena); ++i) {
        runTicks(*arena, 1);
    }
    REQUIRE(hasContestEnded(*arena)); // over well before time up
    REQUIRE(getContestClock(w).time < t.durations.event);
}

TEST_CASE("contests: the narrowing sumo lips push a rig at the edge inwards", "[game][contest]") {
    const Tuning t = createDefaultTuning();
    auto arena = createContestArena(t, makeSetup(ContestType::Sumo, 2, false));
    startContest(*arena);
    ecs::World& w = arena->world;
    // Rig 1 waits right at the lip; rig 0 is held in the middle, out of the way.
    teleport(*arena, 1, Vec2{t.sumo.halfWidth - 0.9f, 0.6f});
    const f32 seconds = t.sumo.shrinkDelay + (t.sumo.halfWidth - t.sumo.minHalf) / t.sumo.shrinkRate + 1.0f;
    f32 fastest = 0.0f;
    f32 widestGap = 0.0f;
    for (u32 i = 0; i < static_cast<u32>(seconds * t.physics.tickHz) && !hasContestEnded(*arena); ++i) {
        teleport(*arena, 0, Vec2{-0.5f, 0.6f});
        runTicks(*arena, 1);
        const Contestant* c = findContestant(w, 1);
        REQUIRE(w.isAlive(c->rig));
        const f32 x = w.get<physics::Pose>(c->rig)->position.x;
        const f32 lip = w.get<physics::Pose>(ecs::getSingleton<SumoState>(w).lips[1])->position.x;
        fastest =
            std::max(fastest, std::fabs(b2Body_GetLinearVelocity(w.get<physics::RigidBody>(c->rig)->id).x));
        widestGap = std::max(widestGap, lip - x);
    }
    REQUIRE(findContestant(w, 1)->lives == findContestant(w, 0)->lives); // never fell out
    // Carried along at the ring's own pace, never kicked ahead of it by a lip that jumps into it
    // (a teleported lip launched it at twice the shrink speed, metres ahead of the edge).
    REQUIRE(fastest < 1.3f * t.sumo.shrinkRate);
    REQUIRE(widestGap < 1.0f);
}
