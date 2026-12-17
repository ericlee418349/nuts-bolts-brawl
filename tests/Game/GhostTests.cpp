#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

#include "Arena/ContestArena.hpp"
#include "Bot/BotBrain.hpp"
#include "Contest/ContestEvents.hpp"
#include "Contest/ContestRules.hpp"
#include "Contest/Ghosts.hpp"
#include "Ecs/EventWorld.hpp"
#include "Ecs/Singleton.hpp"
#include "Rig/RigComponents.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

std::unique_ptr<Arena> CreateGhostArena(ContestType contest, u32 playerCount, const Tuning& t) {
    ContestSetup s;
    s.contest = contest;
    s.playerCount = playerCount;
    s.seed = 3;
    auto arena = CreateContestArena(t, s);
    StartContest(*arena);
    return arena;
}

void KnockOut(Arena& arena, u8 player) {
    Contestant* c = FindContestant(arena.world, player);
    REQUIRE(arena.world.IsAlive(c->rig));
    const b2BodyId body = arena.world.Get<physics::RigidBody>(c->rig)->id;
    b2Body_SetTransform(body, b2Vec2{0.0f, -30.0f}, b2Rot_identity);
}

// Sumo with one life: a knocked-out player stays a ghost while the others play on.
Tuning CreateOneLifeSumoTuning() {
    Tuning t = CreateDefaultTuning();
    t.sumo.lives = 1;
    return t;
}

u32 CountHazards(Arena& arena) {
    return arena.world.Query<GhostHazard>().Count();
}

void RunSeconds(Arena& arena, f32 seconds, InputFrame p0 = {}) {
    std::array<InputFrame, 4> frames{};
    frames[0] = p0;
    const u32 ticks = static_cast<u32>(std::lround(seconds * 60.0f));
    for (u32 i = 0; i < ticks; ++i) {
        arena.Step(frames);
    }
}

} // namespace

TEST_CASE("ghosts: a rig-less player haunts until the rig comes back", "[game][ghost]") {
    const Tuning t = CreateDefaultTuning();
    auto arena = CreateGhostArena(ContestType::Bridge, 2, t);
    RunSeconds(*arena, 0.5f);
    REQUIRE(FindGhost(arena->world, 0) == nullptr);
    KnockOut(*arena, 0);
    RunSeconds(*arena, 0.2f);
    const Ghost* g = FindGhost(arena->world, 0);
    REQUIRE(g != nullptr);
    const Vec2 start = g->position;
    RunSeconds(*arena, 0.5f, InputFrame{AXIS_MAX, 0, 0, 0});
    REQUIRE(FindGhost(arena->world, 0)->position.x > start.x + 2.0f);
    RunSeconds(*arena, t.respawnDelay);
    REQUIRE(arena->world.IsAlive(FindContestant(arena->world, 0)->rig));
    REQUIRE(FindGhost(arena->world, 0) == nullptr);
    REQUIRE(FindGhost(arena->world, 1) == nullptr);
}

TEST_CASE("ghosts: drops wait for the cooldown and hazards expire", "[game][ghost]") {
    const Tuning t = CreateOneLifeSumoTuning();
    auto arena = CreateGhostArena(ContestType::Sumo, 4, t); // one out leaves the contest running
    RunSeconds(*arena, 0.2f);
    KnockOut(*arena, 0);
    RunSeconds(*arena, 0.2f); // out for good: one life
    const InputFrame drop{0, 0, GetActionButton(0), 0};
    RunSeconds(*arena, t.ghosts.dropCooldown * 0.5f - 0.5f, drop);
    REQUIRE(CountHazards(*arena) == 0);
    RunSeconds(*arena, 0.6f, drop);
    REQUIRE(CountHazards(*arena) == 1);
    // Out for good: the next trap comes after half the cooldown.
    RunSeconds(*arena, t.ghosts.dropCooldown * 0.5f - 0.5f, drop);
    REQUIRE(CountHazards(*arena) == 1);
    RunSeconds(*arena, 0.6f, drop);
    REQUIRE(CountHazards(*arena) == 2);
    REQUIRE(FindGhost(arena->world, 0)->drops == 2);
    RunSeconds(*arena, t.ghosts.hazardLife + 0.5f);
    REQUIRE(CountHazards(*arena) == 0);
}

TEST_CASE("ghosts: the oldest hazard goes when a drop passes the cap", "[game][ghost]") {
    Tuning t = CreateOneLifeSumoTuning();
    t.ghosts.dropCooldown = 0.2f;
    t.ghosts.hazardLife = 100.0f;
    auto arena = CreateGhostArena(ContestType::Sumo, 4, t); // one out leaves the contest running
    RunSeconds(*arena, 0.2f);
    KnockOut(*arena, 0);
    RunSeconds(*arena, 0.2f);
    u32 most = 0;
    std::array<InputFrame, 4> frames{};
    frames[0] = InputFrame{0, 0, GetActionButton(0), 0};
    for (int i = 0; i < 60 * 4; ++i) {
        arena->Step(frames);
        most = std::max(most, CountHazards(*arena));
    }
    REQUIRE(FindGhost(arena->world, 0)->drops > MAX_HAZARDS + 3);
    REQUIRE(most == MAX_HAZARDS);
}

TEST_CASE("ghosts: bot ghosts find a target and drop on it", "[game][ghost]") {
    const Tuning t = CreateOneLifeSumoTuning();
    auto arena = CreateGhostArena(ContestType::Sumo, 4, t); // one out leaves the contest running
    BotBrain bot = MakeBot(BotType::Utility, 0, 1);
    RunSeconds(*arena, 0.2f);
    KnockOut(*arena, 0);
    std::array<InputFrame, 4> frames{};
    for (int i = 0; i < 60 * 8; ++i) {
        frames[0] = ThinkBot(arena->world, bot, 1.0f / 60.0f);
        arena->Step(frames);
    }
    REQUIRE(FindGhost(arena->world, 0) != nullptr);
    REQUIRE(FindGhost(arena->world, 0)->drops >= 1);
}

TEST_CASE("ghosts: bot ghosts spread over the rivals instead of all chasing the leader", "[game][ghost]") {
    const Tuning t = CreateOneLifeSumoTuning();
    auto arena = CreateGhostArena(ContestType::Sumo, 4, t);
    std::array<BotBrain, 2> bots{MakeBot(BotType::Utility, 0, 1), MakeBot(BotType::Utility, 1, 1)};
    RunSeconds(*arena, 0.2f);
    KnockOut(*arena, 0);
    KnockOut(*arena, 1);
    std::array<InputFrame, 4> frames{};
    for (int i = 0; i < 60 * 5; ++i) {
        for (u8 p = 0; p < 2; ++p) {
            frames[p] = ThinkBot(arena->world, bots[p], 1.0f / 60.0f);
        }
        arena->Step(frames); // players 2 and 3 stand still
    }
    // The standing rig each ghost hovers over.
    auto hovered = [&](u8 ghostPlayer) {
        const Ghost* g = FindGhost(arena->world, ghostPlayer);
        REQUIRE(g != nullptr);
        u8 best = NO_PLAYER;
        f32 bestDx = 1e9f;
        for (u8 p = 2; p < 4; ++p) {
            const Contestant* c = FindContestant(arena->world, p);
            const f32 dx = std::fabs(arena->world.Get<physics::Pose>(c->rig)->position.x - g->position.x);
            if (dx < bestDx) {
                bestDx = dx;
                best = p;
            }
        }
        return best;
    };
    CHECK(hovered(0) != hovered(1));
}

TEST_CASE("ghosts: a fall soon after touching a ghost's trap credits the ghost", "[game][ghost]") {
    const Tuning t = CreateOneLifeSumoTuning();
    auto arena = CreateGhostArena(ContestType::Sumo, 4, t);
    RunSeconds(*arena, 0.2f);
    KnockOut(*arena, 1);
    RunSeconds(*arena, 0.2f); // seat 1 is out for good and haunts
    const Ghost* ghost = FindGhost(arena->world, 1);
    REQUIRE(ghost != nullptr);
    // Seat 0 stands right under the ghost; the ghost drops its trap on it.
    Contestant* me = FindContestant(arena->world, 0);
    const b2BodyId body = arena->world.Get<physics::RigidBody>(me->rig)->id;
    b2Body_SetTransform(body, b2Vec2{ghost->position.x, 0.8f}, b2Rot_identity);
    b2Body_SetLinearVelocity(body, b2Vec2{0.0f, 0.0f});
    std::array<InputFrame, 4> frames{};
    frames[1].buttons = GetActionButton(0);
    bool hasTouched = false;
    for (u32 i = 0; i < 8 * 60 && !hasTouched; ++i) {
        arena->Step(frames);
        const Rig* rig = arena->world.Get<Rig>(FindContestant(arena->world, 0)->rig);
        hasTouched = rig != nullptr && rig->lastHitBy == 1;
    }
    REQUIRE(hasTouched);
    KnockOut(*arena, 0);
    frames[1] = InputFrame{};
    bool isCredited = false;
    for (u32 i = 0; i < 60 && !isCredited; ++i) {
        arena->Step(frames);
        ecs::ForEachEvent<FallEvent>(arena->world, [&](const FallEvent& e) {
            if (e.player == 0) {
                REQUIRE(e.knockout.has_value());
                REQUIRE(e.knockout->by == 1);
                REQUIRE(e.knockout->weapon.type == HitWeaponType::Trap); // not its rig
                isCredited = true;
            }
        });
    }
    REQUIRE(isCredited);
    REQUIRE(FindContestant(arena->world, 1)->knockouts == 1);
}
