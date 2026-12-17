#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

#include "arena/event_arena.hpp"
#include "bot/bot.hpp"
#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "event/ghosts.hpp"
#include "rig/rig_components.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

std::unique_ptr<Arena> createGhostArena(ContestType contest, u32 playerCount, const Tuning& t) {
    ContestSetup s;
    s.contest = contest;
    s.playerCount = playerCount;
    s.seed = 3;
    auto arena = createContestArena(t, s);
    startContest(*arena);
    return arena;
}

void knockOut(Arena& arena, u8 player) {
    Contestant* c = findContestant(arena.world, player);
    REQUIRE(arena.world.isAlive(c->rig));
    const b2BodyId body = arena.world.get<physics::RigidBody>(c->rig)->id;
    b2Body_SetTransform(body, b2Vec2{0.0f, -30.0f}, b2Rot_identity);
}

// Sumo with one life: a knocked-out player stays a ghost while the others play on.
Tuning createOneLifeSumoTuning() {
    Tuning t = createDefaultTuning();
    t.sumo.lives = 1;
    return t;
}

u32 countHazards(Arena& arena) {
    return arena.world.query<GhostHazard>().count();
}

void runSeconds(Arena& arena, f32 seconds, InputFrame p0 = {}) {
    std::array<InputFrame, 4> frames{};
    frames[0] = p0;
    const u32 ticks = static_cast<u32>(std::lround(seconds * 60.0f));
    for (u32 i = 0; i < ticks; ++i) {
        arena.step(frames);
    }
}

} // namespace

TEST_CASE("ghosts: a rig-less player haunts until the rig comes back", "[game][ghost]") {
    const Tuning t = createDefaultTuning();
    auto arena = createGhostArena(ContestType::Bridge, 2, t);
    runSeconds(*arena, 0.5f);
    REQUIRE(findGhost(arena->world, 0) == nullptr);
    knockOut(*arena, 0);
    runSeconds(*arena, 0.2f);
    const Ghost* g = findGhost(arena->world, 0);
    REQUIRE(g != nullptr);
    const Vec2 start = g->position;
    runSeconds(*arena, 0.5f, InputFrame{kAxisMax, 0, 0, 0});
    REQUIRE(findGhost(arena->world, 0)->position.x > start.x + 2.0f);
    runSeconds(*arena, t.respawnDelay);
    REQUIRE(arena->world.isAlive(findContestant(arena->world, 0)->rig));
    REQUIRE(findGhost(arena->world, 0) == nullptr);
    REQUIRE(findGhost(arena->world, 1) == nullptr);
}

TEST_CASE("ghosts: drops wait for the cooldown and hazards expire", "[game][ghost]") {
    const Tuning t = createOneLifeSumoTuning();
    auto arena = createGhostArena(ContestType::Sumo, 4, t); // one out leaves the contest running
    runSeconds(*arena, 0.2f);
    knockOut(*arena, 0);
    runSeconds(*arena, 0.2f); // out for good: one life
    const InputFrame drop{0, 0, getActionButton(0), 0};
    runSeconds(*arena, t.ghosts.dropCooldown * 0.5f - 0.5f, drop);
    REQUIRE(countHazards(*arena) == 0);
    runSeconds(*arena, 0.6f, drop);
    REQUIRE(countHazards(*arena) == 1);
    // Out for good: the next trap comes after half the cooldown.
    runSeconds(*arena, t.ghosts.dropCooldown * 0.5f - 0.5f, drop);
    REQUIRE(countHazards(*arena) == 1);
    runSeconds(*arena, 0.6f, drop);
    REQUIRE(countHazards(*arena) == 2);
    REQUIRE(findGhost(arena->world, 0)->drops == 2);
    runSeconds(*arena, t.ghosts.hazardLife + 0.5f);
    REQUIRE(countHazards(*arena) == 0);
}

TEST_CASE("ghosts: the oldest hazard goes when a drop passes the cap", "[game][ghost]") {
    Tuning t = createOneLifeSumoTuning();
    t.ghosts.dropCooldown = 0.2f;
    t.ghosts.hazardLife = 100.0f;
    auto arena = createGhostArena(ContestType::Sumo, 4, t); // one out leaves the contest running
    runSeconds(*arena, 0.2f);
    knockOut(*arena, 0);
    runSeconds(*arena, 0.2f);
    u32 most = 0;
    std::array<InputFrame, 4> frames{};
    frames[0] = InputFrame{0, 0, getActionButton(0), 0};
    for (int i = 0; i < 60 * 4; ++i) {
        arena->step(frames);
        most = std::max(most, countHazards(*arena));
    }
    REQUIRE(findGhost(arena->world, 0)->drops > kMaxHazards + 3);
    REQUIRE(most == kMaxHazards);
}

TEST_CASE("ghosts: bot ghosts find a target and drop on it", "[game][ghost]") {
    const Tuning t = createOneLifeSumoTuning();
    auto arena = createGhostArena(ContestType::Sumo, 4, t); // one out leaves the contest running
    BotBrain bot = makeBot(BotType::Utility, 0, 1);
    runSeconds(*arena, 0.2f);
    knockOut(*arena, 0);
    std::array<InputFrame, 4> frames{};
    for (int i = 0; i < 60 * 8; ++i) {
        frames[0] = thinkBot(arena->world, bot, 1.0f / 60.0f);
        arena->step(frames);
    }
    REQUIRE(findGhost(arena->world, 0) != nullptr);
    REQUIRE(findGhost(arena->world, 0)->drops >= 1);
}

TEST_CASE("ghosts: bot ghosts spread over the rivals instead of all chasing the leader", "[game][ghost]") {
    const Tuning t = createOneLifeSumoTuning();
    auto arena = createGhostArena(ContestType::Sumo, 4, t);
    std::array<BotBrain, 2> bots{makeBot(BotType::Utility, 0, 1), makeBot(BotType::Utility, 1, 1)};
    runSeconds(*arena, 0.2f);
    knockOut(*arena, 0);
    knockOut(*arena, 1);
    std::array<InputFrame, 4> frames{};
    for (int i = 0; i < 60 * 5; ++i) {
        for (u8 p = 0; p < 2; ++p) {
            frames[p] = thinkBot(arena->world, bots[p], 1.0f / 60.0f);
        }
        arena->step(frames); // players 2 and 3 stand still
    }
    // The standing rig each ghost hovers over.
    auto hovered = [&](u8 ghostPlayer) {
        const Ghost* g = findGhost(arena->world, ghostPlayer);
        REQUIRE(g != nullptr);
        u8 best = kNoPlayer;
        f32 bestDx = 1e9f;
        for (u8 p = 2; p < 4; ++p) {
            const Contestant* c = findContestant(arena->world, p);
            const f32 dx = std::fabs(arena->world.get<physics::Pose>(c->rig)->position.x - g->position.x);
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
    const Tuning t = createOneLifeSumoTuning();
    auto arena = createGhostArena(ContestType::Sumo, 4, t);
    runSeconds(*arena, 0.2f);
    knockOut(*arena, 1);
    runSeconds(*arena, 0.2f); // seat 1 is out for good and haunts
    const Ghost* ghost = findGhost(arena->world, 1);
    REQUIRE(ghost != nullptr);
    // Seat 0 stands right under the ghost; the ghost drops its trap on it.
    Contestant* me = findContestant(arena->world, 0);
    const b2BodyId body = arena->world.get<physics::RigidBody>(me->rig)->id;
    b2Body_SetTransform(body, b2Vec2{ghost->position.x, 0.8f}, b2Rot_identity);
    b2Body_SetLinearVelocity(body, b2Vec2{0.0f, 0.0f});
    std::array<InputFrame, 4> frames{};
    frames[1].buttons = getActionButton(0);
    bool hasTouched = false;
    for (u32 i = 0; i < 8 * 60 && !hasTouched; ++i) {
        arena->step(frames);
        const Rig* rig = arena->world.get<Rig>(findContestant(arena->world, 0)->rig);
        hasTouched = rig != nullptr && rig->lastHitBy == 1;
    }
    REQUIRE(hasTouched);
    knockOut(*arena, 0);
    frames[1] = InputFrame{};
    bool isCredited = false;
    for (u32 i = 0; i < 60 && !isCredited; ++i) {
        arena->step(frames);
        for (const GameEvent& e : ecs::getSingleton<GameEvents>(arena->world).events) {
            if (e.type == GameEventType::Fall && e.player == 0) {
                REQUIRE(e.other == 1);
                REQUIRE(e.part == kTrapFall); // the ghost's trap, not its rig
                isCredited = true;
            }
        }
    }
    REQUIRE(isCredited);
    REQUIRE(findContestant(arena->world, 1)->knockouts == 1);
}
