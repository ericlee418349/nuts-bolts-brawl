#include <box2d/box2d.h>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>

#include "Arena/Arena.hpp"
#include "Arena/ContestArena.hpp"
#include "Blueprint/Archetypes.hpp"
#include "Blueprint/StarterBlueprint.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/Singleton.hpp"
#include "Level/LevelComponents.hpp"
#include "Physics/PhysicsComponents.hpp"
#include "Rig/RigAssembly.hpp"
#include "Rig/RigComponents.hpp"
#include "Sandbox/SandboxLevel.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

ContestSetup MakeSetup(ContestType contest, u32 playerCount, bool hasStarters) {
    ContestSetup s;
    s.contest = contest;
    s.playerCount = playerCount;
    for (u32 p = 0; p < playerCount; ++p) {
        s.designs[p] = hasStarters ? CreateStarterBlueprint(p) : Blueprint{};
    }
    s.seed = 7;
    return s;
}

void RunTicks(Arena& arena, u32 ticks, InputFrame input = {}) {
    std::array<InputFrame, 4> frames{};
    frames.fill(input);
    for (u32 i = 0; i < ticks; ++i) {
        arena.Step(frames);
    }
}

// Moves a core-only rig (one body) to a point, at rest.
void Teleport(Arena& arena, u8 player, Vec2 to) {
    Contestant* c = FindContestant(arena.world, player);
    REQUIRE(c != nullptr);
    REQUIRE(arena.world.IsAlive(c->rig));
    const b2BodyId body = arena.world.Get<physics::RigidBody>(c->rig)->id;
    b2Body_SetTransform(body, physics::ToB2(to), b2Rot_identity);
    b2Body_SetLinearVelocity(body, b2Vec2{0.0f, 0.0f});
    b2Body_SetAngularVelocity(body, 0.0f);
}

Vec2 GetCorePosition(Arena& arena, u8 player) {
    Contestant* c = FindContestant(arena.world, player);
    return arena.world.Get<physics::Pose>(c->rig)->position;
}

bool HasEvent(Arena& arena, GameEventType type, u8 player) {
    for (const GameEvent& e : ecs::GetSingleton<GameEvents>(arena.world).events) {
        if (e.type == type && e.player == player) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("contests: every contest builds and runs ten seconds with full rigs", "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    for (u32 id = 0; id < CONTEST_COUNT; ++id) {
        auto arena = CreateContestArena(t, MakeSetup(static_cast<ContestType>(id), 4, true));
        StartContest(*arena);
        std::array<InputFrame, 4> frames{};
        for (u64 tick = 0; tick < 600; ++tick) {
            for (u32 p = 0; p < 4; ++p) {
                frames[p] = CreateScriptedDriveInput(tick, p);
            }
            arena->Step(frames);
        }
        arena->world.Query<physics::Pose>().Each([](ecs::Entity, const physics::Pose& p) {
            REQUIRE(std::isfinite(p.position.x));
            REQUIRE(std::isfinite(p.position.y));
        });
        const Ranking r = RankContest(*arena);
        REQUIRE(r.count == 4);
        INFO(GetContestRules(static_cast<ContestType>(id)).name);
        REQUIRE(GetContestClock(arena->world).time > 9.9f);
    }
}

TEST_CASE("contests: the bridge conveyor carries a resting rig backwards", "[game][contest]") {
    auto arena = CreateContestArena(CreateDefaultTuning(), MakeSetup(ContestType::Bridge, 1, false));
    Teleport(*arena, 0, Vec2{34.0f, 0.6f});
    RunTicks(*arena, 30);
    const f32 x0 = GetCorePosition(*arena, 0).x;
    RunTicks(*arena, 60);
    REQUIRE(GetCorePosition(*arena, 0).x < x0 - 1.0f);
}

TEST_CASE("contests: a bare core rolls up to the bridge's high section", "[game][contest]") {
    auto arena = CreateContestArena(CreateDefaultTuning(), MakeSetup(ContestType::Bridge, 1, false));
    StartContest(*arena);
    Teleport(*arena, 0, Vec2{58.5f, 0.6f});
    InputFrame right{};
    right.moveX = AXIS_MAX;
    RunTicks(*arena, 3 * 60, right);
    // A sheer 1.3 m step held ground rigs up for ten seconds or more; the ramp takes two.
    REQUIRE(GetCorePosition(*arena, 0).x > 63.0f);
    REQUIRE(GetCorePosition(*arena, 0).y > 1.3f);
}

TEST_CASE("contests: crossing the bridge finish line places the rig", "[game][contest]") {
    auto arena = CreateContestArena(CreateDefaultTuning(), MakeSetup(ContestType::Bridge, 2, false));
    StartContest(*arena);
    Teleport(*arena, 1, Vec2{93.0f, 2.0f});
    InputFrame right{};
    right.moveX = 127;
    bool hasSeenFinish = false;
    for (int i = 0; i < 180 && !hasSeenFinish; ++i) {
        RunTicks(*arena, 1, right);
        hasSeenFinish = HasEvent(*arena, GameEventType::Finish, 1);
    }
    REQUIRE(hasSeenFinish);
    const Contestant& c = *FindContestant(arena->world, 1);
    REQUIRE(c.isFinished == 1);
    REQUIRE(c.finishPlace == 1);
    REQUIRE(GetContestClock(arena->world).firstFinishTime >= 0.0f);
    const Ranking r = RankContest(*arena);
    REQUIRE(r.order[0] == 1);             // finished beats further progress
    REQUIRE_FALSE(IsContestOver(*arena)); // player 0 still racing
}

TEST_CASE("contests: hill boulders roll down from the summit and are cleared at the foot",
          "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Hill, 1, false));
    StartContest(*arena);
    auto boulders = [&] {
        u32 n = 0;
        f32 lowest = 1e9f;
        arena->world.Query<Boulder, physics::Pose>().Each(
            [&](ecs::Entity, const Boulder&, const physics::Pose& p) {
                ++n;
                lowest = std::min(lowest, p.position.x);
            });
        return std::pair{n, lowest};
    };
    REQUIRE(boulders().first == 0);
    RunTicks(*arena, static_cast<u32>((t.hill.firstBoulder + 0.1f) * 60.0f));
    REQUIRE(boulders().first == 1);
    REQUIRE(boulders().second > HILL_SLOPES.back().x); // on the summit
    u32 most = 0;
    f32 lowest = 1e9f;
    for (int s = 0; s < 30; ++s) {
        RunTicks(*arena, 60);
        most = std::max(most, boulders().first);
        lowest = std::min(lowest, boulders().second);
    }
    REQUIRE(lowest < HILL_SLOPES[1].x); // rolled all the way down the first slope
    // Gone at the foot or when old: never more than life / shortest gap on the hill at once.
    const f32 gap = t.hill.boulderInterval - t.hill.boulderJitter;
    REQUIRE(most <= static_cast<u32>(t.hill.boulderLife / gap) + 1u);
}

TEST_CASE("contests: crossing the hill's summit flag places the rig", "[game][contest]") {
    auto arena = CreateContestArena(CreateDefaultTuning(), MakeSetup(ContestType::Hill, 2, false));
    StartContest(*arena);
    Teleport(*arena, 0, Vec2{HILL_FINISH_X - 3.0f, HILL_SLOPES.back().y + 0.6f});
    InputFrame right{};
    right.moveX = AXIS_MAX;
    bool hasSeenFinish = false;
    for (int i = 0; i < 240 && !hasSeenFinish; ++i) {
        RunTicks(*arena, 1, right);
        hasSeenFinish = HasEvent(*arena, GameEventType::Finish, 0);
    }
    REQUIRE(hasSeenFinish);
    REQUIRE(FindContestant(arena->world, 0)->finishPlace == 1);
    REQUIRE(RankContest(*arena).order[0] == 0);
}

TEST_CASE("contests: a fall on the hill respawns at the last landing reached", "[game][contest]") {
    auto arena = CreateContestArena(CreateDefaultTuning(), MakeSetup(ContestType::Hill, 1, false));
    StartContest(*arena);
    FindContestant(arena->world, 0)->checkpoint = 2;
    const SpawnPoint at =
        GetContestRules(ContestType::Hill).respawnPoint(arena->world, *FindContestant(arena->world, 0));
    REQUIRE(std::fabs(at.x - HILL_CHECKPOINTS[2].x) < 2.0f);
    REQUIRE(at.groundY == HILL_CHECKPOINTS[2].y);
}

TEST_CASE("contests: bridge ranking puts finishers first by time, then by progress", "[game][contest]") {
    const ContestRules& rules = GetContestRules(ContestType::Bridge);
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
    const Tuning t = CreateDefaultTuning();
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Ring, 2, false));
    StartContest(*arena);
    RunTicks(*arena, 10);
    for (int life = 0; life < 3; ++life) {
        Contestant* c = FindContestant(arena->world, 0);
        REQUIRE(arena->world.IsAlive(c->rig));
        Rig* rig = arena->world.Get<Rig>(c->rig);
        rig->lastHitBy = 1;
        rig->lastHitTick = arena->tick;
        Teleport(*arena, 0, Vec2{0.0f, -20.0f});
        RunTicks(*arena, 2);
        REQUIRE(FindContestant(arena->world, 0)->lives == static_cast<u8>(2 - life));
        RunTicks(*arena, static_cast<u32>(t.respawnDelay * 60.0f) + 5);
    }
    const Contestant& out = *FindContestant(arena->world, 0);
    REQUIRE(out.isEliminated == 1);
    REQUIRE(out.eliminatedOrder == 1);
    REQUIRE_FALSE(arena->world.IsAlive(out.rig));
    REQUIRE(FindContestant(arena->world, 1)->ringKnockouts == 3);
    REQUIRE(FindContestant(arena->world, 1)->knockouts == 3); // the awards' count, kept in every contest
    REQUIRE(IsContestOver(*arena));
    const Ranking r = RankContest(*arena);
    REQUIRE(r.order[0] == 1);
    REQUIRE(r.order[1] == 0);
}

TEST_CASE("contests: a fall during the countdown respawns without costing a life", "[game][contest]") {
    auto arena = CreateContestArena(CreateDefaultTuning(), MakeSetup(ContestType::Ring, 2, false));
    Teleport(*arena, 0, Vec2{0.0f, -20.0f});
    RunTicks(*arena, 120);
    const Contestant& c = *FindContestant(arena->world, 0);
    REQUIRE(c.lives == 3);
    REQUIRE(arena->world.IsAlive(c.rig));
}

TEST_CASE("contests: the contest ends itself when the time is up, and nothing scores after",
          "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Heist, 2, false));
    StartContest(*arena);
    RunTicks(*arena, 1);
    REQUIRE_FALSE(HasContestEnded(*arena));
    GetContestClock(arena->world).time = t.durations.event;
    RunTicks(*arena, 1);
    REQUIRE(HasContestEnded(*arena));

    HeistState& h = ecs::GetSingleton<HeistState>(arena->world);
    h.lastTouchPlayer = 1;
    b2Body_SetTransform(arena->world.Get<physics::RigidBody>(h.ball)->id, b2Vec2{18.0f, 1.5f},
                        b2Rot_identity);
    RunTicks(*arena, 1);
    REQUIRE(FindContestant(arena->world, 1)->goals == 0);
    REQUIRE_FALSE(HasEvent(*arena, GameEventType::Goal, 1));
}

TEST_CASE("contests: a fall in the outro costs no life and counts no fall", "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Ring, 2, false));
    StartContest(*arena);
    GetContestClock(arena->world).time = t.durations.event;
    RunTicks(*arena, 1);
    REQUIRE(HasContestEnded(*arena));
    Teleport(*arena, 0, Vec2{0.0f, -20.0f});
    RunTicks(*arena, 2);
    const Contestant& c = *FindContestant(arena->world, 0);
    REQUIRE(c.lives == static_cast<u8>(t.levels.ring.lives));
    REQUIRE(c.falls == 0);
    REQUIRE(c.isEliminated == 0);
}

TEST_CASE("contests: the first finish cuts the bridge to finishRush seconds", "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    ContestClock clock{};
    clock.firstFinishTime = -1.0f;
    REQUIRE(GetContestTimeLimit(t, clock) == t.durations.event);
    clock.firstFinishTime = 5.0f;
    REQUIRE(GetContestTimeLimit(t, clock) == 5.0f + t.durations.finishRush);
    clock.firstFinishTime = t.durations.event - 1.0f;
    REQUIRE(GetContestTimeLimit(t, clock) == t.durations.event);
}

TEST_CASE("contests: an old hit earns no knockout", "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Ring, 2, false));
    StartContest(*arena);
    RunTicks(*arena, static_cast<u32>(t.lastHitMemorySeconds * 60.0f) + 30);
    Rig* rig = arena->world.Get<Rig>(FindContestant(arena->world, 0)->rig);
    rig->lastHitBy = 1;
    rig->lastHitTick = 0; // long ago
    Teleport(*arena, 0, Vec2{0.0f, -20.0f});
    RunTicks(*arena, 2);
    REQUIRE(FindContestant(arena->world, 1)->ringKnockouts == 0);
    REQUIRE(FindContestant(arena->world, 1)->knockouts == 0);
    REQUIRE(FindContestant(arena->world, 0)->lives == 2);
}

TEST_CASE("contests: a goal counts for the last toucher; an untouched ball scores nobody",
          "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Heist, 3, false));
    StartContest(*arena);
    HeistState& h = ecs::GetSingleton<HeistState>(arena->world);
    const b2BodyId ball = arena->world.Get<physics::RigidBody>(h.ball)->id;

    h.lastTouchPlayer = 2;
    b2Body_SetTransform(ball, b2Vec2{18.0f, 1.5f}, b2Rot_identity);
    RunTicks(*arena, 1);
    REQUIRE(FindContestant(arena->world, 2)->goals == 1);
    REQUIRE(HasEvent(*arena, GameEventType::Goal, 2));

    RunTicks(*arena, static_cast<u32>(t.levels.heist.goalResetSeconds * 60.0f) + 2);
    const b2Vec2 back = b2Body_GetPosition(ball);
    REQUIRE(std::fabs(back.x) < 1.0f);
    REQUIRE(ecs::GetSingleton<HeistState>(arena->world).lastTouchPlayer == NO_PLAYER);

    b2Body_SetTransform(ball, b2Vec2{-18.0f, 1.5f}, b2Rot_identity);
    RunTicks(*arena, 1);
    REQUIRE(HasEvent(*arena, GameEventType::OwnGoal, NO_PLAYER));
    u32 goals = 0;
    for (u8 p = 0; p < 3; ++p) {
        goals += FindContestant(arena->world, p)->goals;
    }
    REQUIRE(goals == 1);
    REQUIRE(RankContest(*arena).order[0] == 2);
}

TEST_CASE("contests: tied contestants share the better place", "[game][contest]") {
    auto arena = CreateContestArena(CreateDefaultTuning(), MakeSetup(ContestType::Heist, 4, false));
    StartContest(*arena);
    Ranking r = RankContest(*arena);
    REQUIRE(r.count == 4);
    REQUIRE(r.place == std::array<u8, MAX_CONTESTANTS>{0, 0, 0, 0}); // 0:0, nobody scored
    FindContestant(arena->world, 2)->goals = 1;
    FindContestant(arena->world, 3)->goals = 1;
    r = RankContest(*arena);
    REQUIRE(r.order == std::array<u8, MAX_CONTESTANTS>{2, 3, 0, 1});
    REQUIRE(r.place == std::array<u8, MAX_CONTESTANTS>{0, 0, 2, 2});
}

TEST_CASE("contests: a broken part leaves the contestant's design and stays gone after respawn",
          "[game][contest]") {
    Tuning t = CreateDefaultTuning();
    t.autoPickupDelay = 1e6f; // the respawned rig would take its part back where it fell
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Bridge, 1, true));
    RunTicks(*arena, 10);
    Contestant* c = FindContestant(arena->world, 0);
    const u8 before = c->design.count;
    ecs::Entity part{};
    arena->world.Query<RigPart>(ecs::Without<Debris>{}).Each([&](ecs::Entity e, const RigPart& p) {
        if (p.node == 0) {
            part = e;
        }
    });
    REQUIRE_FALSE(part.IsNull());
    DetachPart(arena->world, part);
    RunTicks(*arena, 1);
    REQUIRE(FindContestant(arena->world, 0)->design.count == before - 1);
    Teleport(*arena, 0, Vec2{0.0f, -20.0f});
    RunTicks(*arena, 200);
    c = FindContestant(arena->world, 0);
    REQUIRE(arena->world.IsAlive(c->rig));
    REQUIRE(arena->world.Get<RigDesign>(c->rig)->blueprint.count == before - 1);
}

TEST_CASE("contests: the same inputs replay to the same state", "[game][contest][determinism]") {
    for (u32 id = 0; id < CONTEST_COUNT; ++id) {
        u64 hashes[2] = {};
        for (u64& out : hashes) {
            auto arena =
                CreateContestArena(CreateDefaultTuning(), MakeSetup(static_cast<ContestType>(id), 4, true));
            StartContest(*arena);
            std::array<InputFrame, 4> frames{};
            for (u64 tick = 0; tick < 360; ++tick) {
                for (u32 p = 0; p < 4; ++p) {
                    frames[p] = CreateScriptedDriveInput(tick, p);
                }
                arena->Step(frames);
            }
            out = arena->ComputeStateHash();
        }
        REQUIRE(hashes[0] == hashes[1]);
    }
}

TEST_CASE("contests: sumo with one life is one fall and out, last rig in the ring wins", "[game][contest]") {
    Tuning t = CreateDefaultTuning();
    t.sumo.lives = 1;
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Sumo, 3, false));
    StartContest(*arena);
    RunTicks(*arena, 10);
    REQUIRE_FALSE(IsContestOver(*arena));
    Rig* rig = arena->world.Get<Rig>(FindContestant(arena->world, 0)->rig);
    rig->lastHitBy = 2;
    rig->lastHitTick = arena->tick;
    Teleport(*arena, 0, Vec2{0.0f, -20.0f});
    RunTicks(*arena, static_cast<u32>(t.respawnDelay * 60.0f) + 10);
    REQUIRE(FindContestant(arena->world, 0)->isEliminated == 1);
    REQUIRE_FALSE(arena->world.IsAlive(FindContestant(arena->world, 0)->rig));
    REQUIRE(FindContestant(arena->world, 2)->ringKnockouts == 1);
    REQUIRE_FALSE(IsContestOver(*arena));
    Teleport(*arena, 1, Vec2{t.sumo.halfWidth + 3.0f, -20.0f});
    RunTicks(*arena, 5);
    REQUIRE(IsContestOver(*arena));
    const Ranking r = RankContest(*arena);
    REQUIRE(r.order[0] == 2);
    REQUIRE(r.order[1] == 1);
    REQUIRE(r.order[2] == 0);
}

TEST_CASE("contests: a rig standing on the sumo ring stays in", "[game][contest]") {
    auto arena = CreateContestArena(CreateDefaultTuning(), MakeSetup(ContestType::Sumo, 4, true));
    StartContest(*arena);
    RunTicks(*arena, 300);
    arena->world.Query<Contestant>().Each(
        [](ecs::Entity, const Contestant& c) { REQUIRE(c.isEliminated == 0); });
}

TEST_CASE("contests: low gravity lets the same jump go higher", "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    auto peak = [&](Mutator m) {
        ContestSetup s = MakeSetup(ContestType::Sumo, 1, false);
        s.mutator = m;
        auto arena = CreateContestArena(t, s);
        StartContest(*arena);
        RunTicks(*arena, 60);
        REQUIRE(GetContestClock(arena->world).mutator == m);
        const f32 ground = GetCorePosition(*arena, 0).y;
        f32 top = ground;
        std::array<InputFrame, 4> frames{};
        frames[0].buttons = ButtonJump;
        for (int i = 0; i < 90; ++i) {
            arena->Step(frames);
            frames[0].buttons = 0;
            top = std::max(top, GetCorePosition(*arena, 0).y);
        }
        return top - ground;
    };
    const f32 normal = peak(Mutator::None);
    const f32 low = peak(Mutator::LowGravity);
    REQUIRE(normal > 0.3f);
    REQUIRE(low > normal * 1.5f);
}

TEST_CASE("contests: ice makes the whole level slippery", "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    auto mostGrip = [&](Mutator m) {
        ContestSetup s = MakeSetup(ContestType::Bridge, 1, false);
        s.mutator = m;
        auto arena = CreateContestArena(t, s);
        ecs::World& w = arena->world;
        f32 most = 0.0f;
        w.Query<physics::RigidBody>().Each([&](ecs::Entity e, const physics::RigidBody& rb) {
            if (!w.Has<StaticBox>(e)) {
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
        ContestSetup s = MakeSetup(ContestType::Sumo, 1, false);
        s.mutator = m;
        auto arena = CreateContestArena(CreateDefaultTuning(), s);
        StartContest(*arena);
        RunTicks(*arena, 30);
        const f32 x0 = GetCorePosition(*arena, 0).x;
        RunTicks(*arena, 60);
        return GetCorePosition(*arena, 0).x - x0;
    };
    REQUIRE(std::fabs(drift(Mutator::None)) < 0.2f);
    REQUIRE(drift(Mutator::Wind) > 0.5f); // the first gust blows towards +x, into the ring
}

TEST_CASE("contests: start slots are a seeded shuffle, not the seat order", "[game][contest][fairness]") {
    const Tuning t = CreateDefaultTuning();
    std::array<std::array<u32, MAX_CONTESTANTS>, MAX_CONTESTANTS> slotCount{}; // [seat][slot]
    for (u64 seed = 1; seed <= 64; ++seed) {
        ContestSetup s = MakeSetup(ContestType::Bridge, 4, false);
        s.seed = seed;
        auto arena = CreateContestArena(t, s);
        std::array<u8, MAX_CONTESTANTS> seen{};
        for (u8 p = 0; p < 4; ++p) {
            const Contestant* c = FindContestant(arena->world, p);
            REQUIRE(c->startSlotIndex < MAX_CONTESTANTS);
            ++seen[c->startSlotIndex];
            ++slotCount[p][c->startSlotIndex];
            // The rig stands on its slot's spawn point.
            REQUIRE(std::fabs(
                        GetCorePosition(*arena, p).x -
                        GetContestRules(ContestType::Bridge).spawnPoint(arena->world, c->startSlotIndex).x) <
                    0.5f);
        }
        REQUIRE(seen == std::array<u8, MAX_CONTESTANTS>{1, 1, 1, 1}); // a permutation
    }
    // Every seat starts from every slot some of the time.
    for (u32 p = 0; p < MAX_CONTESTANTS; ++p) {
        for (u32 slot = 0; slot < MAX_CONTESTANTS; ++slot) {
            REQUIRE(slotCount[p][slot] >= 6);
        }
    }
}

TEST_CASE("contests: the same seed gives the same start slots", "[game][contest][fairness]") {
    const Tuning t = CreateDefaultTuning();
    auto a = CreateContestArena(t, MakeSetup(ContestType::Sumo, 4, false));
    auto b = CreateContestArena(t, MakeSetup(ContestType::Sumo, 4, false));
    for (u8 p = 0; p < 4; ++p) {
        REQUIRE(FindContestant(a->world, p)->startSlotIndex == FindContestant(b->world, p)->startSlotIndex);
    }
}

TEST_CASE("contests: a contested crown stays with its holder, else goes to a random toucher",
          "[game][contest][fairness]") {
    Pcg32 rng(5, 9);
    REQUIRE(PickToucher(0u, 2, rng) == NO_PLAYER);
    REQUIRE(PickToucher(1u << 3, NO_PLAYER, rng) == 3);
    REQUIRE(PickToucher((1u << 0) | (1u << 2), 2, rng) == 2); // the holder keeps it
    std::array<u32, MAX_CONTESTANTS> wins{};
    for (u32 i = 0; i < 400; ++i) {
        ++wins[PickToucher((1u << 0) | (1u << 1) | (1u << 3), NO_PLAYER, rng)];
    }
    REQUIRE(wins[2] == 0);
    for (const u32 p : {0u, 1u, 3u}) {
        REQUIRE(wins[p] > 80); // about a third each, never the lowest seat by rule
    }
}

TEST_CASE("contests: a sumo fall costs a life and comes back while lives last", "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    REQUIRE(t.sumo.lives >= 2);
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Sumo, 3, false));
    StartContest(*arena);
    RunTicks(*arena, 10);
    Teleport(*arena, 0, Vec2{0.0f, -20.0f});
    RunTicks(*arena, static_cast<u32>(t.respawnDelay * 60.0f) + 10);
    const Contestant* c = FindContestant(arena->world, 0);
    REQUIRE(c->isEliminated == 0);
    REQUIRE(c->lives == static_cast<u8>(t.sumo.lives) - 1);
    REQUIRE(arena->world.IsAlive(c->rig));
}

TEST_CASE("contests: at time up, the sumo rig nearer the middle places first", "[game][contest][fairness]") {
    const Tuning t = CreateDefaultTuning();
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Sumo, 2, false));
    StartContest(*arena);
    Teleport(*arena, 0, Vec2{t.sumo.halfWidth - 1.0f, 0.6f});
    Teleport(*arena, 1, Vec2{0.5f, 0.6f});
    RunTicks(*arena, 2);
    const Ranking r = RankContest(*arena);
    REQUIRE(r.order[0] == 1);
    REQUIRE(r.place == std::array<u8, MAX_CONTESTANTS>{0, 1, 0, 0});
}

TEST_CASE("contests: level heist goals go to the rig that held the crown longer",
          "[game][contest][fairness]") {
    auto arena = CreateContestArena(CreateDefaultTuning(), MakeSetup(ContestType::Heist, 3, false));
    StartContest(*arena);
    HeistState& h = ecs::GetSingleton<HeistState>(arena->world);
    h.lastTouchPlayer = 2;
    RunTicks(*arena, 30);
    REQUIRE(FindContestant(arena->world, 2)->holdTime > 0.4f);
    REQUIRE(FindContestant(arena->world, 0)->holdTime == 0.0f);
    const Ranking r = RankContest(*arena);
    REQUIRE(r.order[0] == 2);
    REQUIRE(r.place[0] == 0);
    REQUIRE(r.place[1] == 1); // 0:0 on goals, but seat 2 held it
}

namespace {

// Left and right edge of every body of a rig, from Box2D's shape bounds.
std::array<f32, 2> MeasureRigSpan(Arena& arena, ecs::Entity core) {
    std::array<f32, 2> span{1e9f, -1e9f};
    arena.world.Query<RigPart, physics::RigidBody>().Each(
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
    const Tuning t = CreateDefaultTuning();
    for (const Archetype& a : CreateBuiltinArchetypes()) {
        for (u32 id = 0; id < CONTEST_COUNT; ++id) {
            ContestSetup s;
            s.contest = static_cast<ContestType>(id);
            s.playerCount = 4;
            s.designs.fill(a.blueprint);
            s.seed = 3;
            auto arena = CreateContestArena(t, s);
            std::array<std::array<f32, 2>, 4> spans{};
            for (u8 p = 0; p < 4; ++p) {
                spans[p] = MeasureRigSpan(*arena, FindContestant(arena->world, p)->rig);
            }
            std::sort(spans.begin(), spans.end());
            const SpawnRoom room = GetContestRules(s.contest).spawnRoom(arena->world);
            INFO(a.name << " room in " << GetContestRules(s.contest).name);
            CHECK(spans[0][0] >= room.leftWall - 0.01f);
            CHECK(spans[3][1] <= room.rightWall + 0.01f);
            for (u32 i = 1; i < 4; ++i) {
                INFO(a.name << " in " << GetContestRules(s.contest).name);
                CHECK(spans[i][0] - spans[i - 1][1] > 0.1f);
            }
        }
    }
}

TEST_CASE("contests: the sumo ring narrows to its minimum, lips and respawns follow", "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Sumo, 2, false));
    StartContest(*arena);
    ecs::World& w = arena->world;
    REQUIRE(ecs::GetSingleton<SumoState>(w).halfWidth == t.sumo.halfWidth);
    const f32 seconds = t.sumo.shrinkDelay + (t.sumo.halfWidth - t.sumo.minHalf) / t.sumo.shrinkRate + 1.0f;
    for (u32 i = 0; i < static_cast<u32>(seconds * t.physics.tickHz) && !HasContestEnded(*arena); ++i) {
        Teleport(*arena, 0, Vec2{-0.5f, 0.6f}); // two core-only rigs kept apart in the middle
        Teleport(*arena, 1, Vec2{0.5f, 0.6f});
        RunTicks(*arena, 1);
    }
    const SumoState& sumo = ecs::GetSingleton<SumoState>(w);
    REQUIRE(sumo.halfWidth == t.sumo.minHalf);
    REQUIRE(w.Get<StaticBox>(sumo.floor)->halfSize.x == t.sumo.minHalf); // what the view draws
    const Vec2 rightLip = w.Get<physics::Pose>(sumo.lips[1])->position;
    REQUIRE(rightLip.x < t.sumo.minHalf);
    REQUIRE(rightLip.x > t.sumo.minHalf - 0.5f);
    const SpawnPoint back = GetContestRules(ContestType::Sumo).respawnPoint(w, *FindContestant(w, 1));
    REQUIRE(std::fabs(back.x) < t.sumo.minHalf - 0.5f);
}

TEST_CASE("contests: a sumo stand-off ends in sudden death before time up", "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Sumo, 2, false));
    StartContest(*arena);
    ecs::World& w = arena->world;
    const f32 atMin = t.sumo.shrinkDelay + (t.sumo.halfWidth - t.sumo.minHalf) / t.sumo.shrinkRate;
    const f32 gone = atMin + t.sumo.suddenDeath + (t.sumo.minHalf - t.sumo.finalHalf) / t.sumo.shrinkRate;
    REQUIRE(gone + t.respawnDelay + 4.0f < t.durations.event);
    // Two core-only rigs kept apart in the middle until the ring is gone, then left alone.
    while (GetContestClock(w).time < gone + 0.1f && !HasContestEnded(*arena)) {
        Teleport(*arena, 0, Vec2{-0.3f, 0.6f});
        Teleport(*arena, 1, Vec2{0.3f, 0.6f});
        RunTicks(*arena, 1);
    }
    const SumoState& sumo = ecs::GetSingleton<SumoState>(w);
    REQUIRE(sumo.halfWidth == t.sumo.finalHalf);
    REQUIRE(b2Body_GetShapeCount(w.Get<physics::RigidBody>(sumo.floor)->id) == 0);      // no floor left
    REQUIRE(w.Get<physics::Pose>(sumo.lips[1])->position.y < GetContestClock(w).killY); // nothing to perch on
    for (u32 i = 0;
         i < static_cast<u32>((t.respawnDelay + 4.0f) * t.physics.tickHz) && !HasContestEnded(*arena); ++i) {
        RunTicks(*arena, 1);
    }
    REQUIRE(HasContestEnded(*arena)); // over well before time up
    REQUIRE(GetContestClock(w).time < t.durations.event);
}

TEST_CASE("contests: the narrowing sumo lips push a rig at the edge inwards", "[game][contest]") {
    const Tuning t = CreateDefaultTuning();
    auto arena = CreateContestArena(t, MakeSetup(ContestType::Sumo, 2, false));
    StartContest(*arena);
    ecs::World& w = arena->world;
    // Rig 1 waits right at the lip; rig 0 is held in the middle, out of the way.
    Teleport(*arena, 1, Vec2{t.sumo.halfWidth - 0.9f, 0.6f});
    const f32 seconds = t.sumo.shrinkDelay + (t.sumo.halfWidth - t.sumo.minHalf) / t.sumo.shrinkRate + 1.0f;
    f32 fastest = 0.0f;
    f32 widestGap = 0.0f;
    for (u32 i = 0; i < static_cast<u32>(seconds * t.physics.tickHz) && !HasContestEnded(*arena); ++i) {
        Teleport(*arena, 0, Vec2{-0.5f, 0.6f});
        RunTicks(*arena, 1);
        const Contestant* c = FindContestant(w, 1);
        REQUIRE(w.IsAlive(c->rig));
        const f32 x = w.Get<physics::Pose>(c->rig)->position.x;
        const f32 lip = w.Get<physics::Pose>(ecs::GetSingleton<SumoState>(w).lips[1])->position.x;
        fastest =
            std::max(fastest, std::fabs(b2Body_GetLinearVelocity(w.Get<physics::RigidBody>(c->rig)->id).x));
        widestGap = std::max(widestGap, lip - x);
    }
    REQUIRE(FindContestant(w, 1)->lives == FindContestant(w, 0)->lives); // never fell out
    // Carried along at the ring's own pace, never kicked ahead of it by a lip that jumps into it
    // (a teleported lip launched it at twice the shrink speed, metres ahead of the edge).
    REQUIRE(fastest < 1.3f * t.sumo.shrinkRate);
    REQUIRE(widestGap < 1.0f);
}
