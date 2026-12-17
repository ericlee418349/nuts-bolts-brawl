#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <vector>

#include "Blueprint/Archetypes.hpp"
#include "Blueprint/Blueprint.hpp"
#include "Bot/BotBrain.hpp"
#include "Bot/BotDesign.hpp"
#include "Contest/ContestRules.hpp"
#include "Physics/PhysicsComponents.hpp"
#include "Rig/RigComponents.hpp"

#include "Arena/ContestArena.hpp"
#include "Blueprint/StarterBlueprint.hpp"
#include <box2d/box2d.h>

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

struct Result {
    std::array<f32, 4> progress{};
    std::array<u16, 4> kos{};
    std::array<u16, 4> goals{};
    std::array<u16, 4> falls{};
    u32 eliminated = 0;
    bool isOver = false;
    f32 time = 0;
};

// types[p] < 0: idle player.
Result PlayContest(ContestType contest, std::array<int, 4> types, u32 playerCount, u32 seconds,
                   bool hasStarters, u64 seed = 3) {
    ContestSetup s;
    s.contest = contest;
    s.playerCount = playerCount;
    for (u32 p = 0; p < playerCount; ++p) {
        s.designs[p] = hasStarters ? CreateStarterBlueprint(p) : Blueprint{};
    }
    s.seed = seed;
    // The test's own limit decides how long they play, not the contest clock or the finish rush.
    Tuning tuning = CreateDefaultTuning();
    tuning.durations.event = std::max(tuning.durations.event, static_cast<f32>(seconds));
    tuning.durations.finishRush = tuning.durations.event;
    auto arena = CreateContestArena(tuning, s);
    StartContest(*arena);
    std::vector<BotBrain> bots;
    bots.reserve(playerCount);
    for (u32 p = 0; p < playerCount; ++p) {
        bots.push_back(MakeBot(types[p] == 1 ? BotType::Utility : BotType::Masher, static_cast<u8>(p), seed));
    }
    std::array<InputFrame, 4> frames{};
    Result r;
    for (u32 t = 0; t < seconds * 60 && !IsContestOver(*arena); ++t) {
        for (u32 p = 0; p < playerCount; ++p) {
            frames[p] = types[p] < 0 ? InputFrame{} : ThinkBot(arena->world, bots[p], 1.0f / 60.0f);
        }
        arena->Step(std::span<const InputFrame>(frames.data(), playerCount));
    }
    for (u32 p = 0; p < playerCount; ++p) {
        const Contestant& c = *FindContestant(arena->world, static_cast<u8>(p));
        r.progress[p] = c.progress;
        r.kos[p] = c.ringKnockouts;
        r.goals[p] = c.goals;
        r.falls[p] = c.falls;
        r.eliminated += c.isEliminated;
    }
    r.isOver = IsContestOver(*arena);
    r.time = GetContestClock(arena->world).time;
    return r;
}

} // namespace

f32 ComputeMean(const std::array<f32, 4>& v) {
    return (v[0] + v[1] + v[2] + v[3]) * 0.25f;
}

TEST_CASE("bots: utility bots get much further over the bridge than mashers or idlers", "[game][bot]") {
    for (const bool hasStarters : {false, true}) {
        const Result idle = PlayContest(ContestType::Bridge, {-1, -1, -1, -1}, 4, 40, hasStarters);
        const Result mash = PlayContest(ContestType::Bridge, {0, 0, 0, 0}, 4, 40, hasStarters);
        const Result util = PlayContest(ContestType::Bridge, {1, 1, 1, 1}, 4, 40, hasStarters);
        INFO("starters " << hasStarters << ": idle " << ComputeMean(idle.progress) << " mash "
                         << ComputeMean(mash.progress) << " util " << ComputeMean(util.progress));
        REQUIRE(ComputeMean(util.progress) > ComputeMean(mash.progress) + 20.0f);
        REQUIRE(ComputeMean(mash.progress) > ComputeMean(idle.progress));
        for (const f32 p : util.progress) {
            REQUIRE(p > 40.0f); // every utility bot clears the first gap and the conveyor
        }
    }
}

TEST_CASE("bots: four utility bots finish a ring match by knockouts", "[game][bot]") {
    const Result r = PlayContest(ContestType::Ring, {1, 1, 1, 1}, 4, 90, true);
    REQUIRE(r.isOver);
    REQUIRE(r.eliminated == 3);
    REQUIRE(r.kos[0] + r.kos[1] + r.kos[2] + r.kos[3] >= 3);
}

TEST_CASE("bots: utility bots score in the heist", "[game][bot]") {
    const Result r = PlayContest(ContestType::Heist, {1, 1, 1, 1}, 4, 60, false);
    REQUIRE(r.goals[0] + r.goals[1] + r.goals[2] + r.goals[3] >= 2);
}

TEST_CASE("bots: nothing is pressed before the contest starts", "[game][bot]") {
    ContestSetup s;
    s.playerCount = 2;
    auto arena = CreateContestArena(CreateDefaultTuning(), s);
    BotBrain utility = MakeBot(BotType::Utility, 0, 1);
    BotBrain masher = MakeBot(BotType::Masher, 1, 1);
    for (int i = 0; i < 30; ++i) {
        const InputFrame a = ThinkBot(arena->world, utility, 1.0f / 60.0f);
        const InputFrame b = ThinkBot(arena->world, masher, 1.0f / 60.0f);
        REQUIRE(a.moveX == 0);
        REQUIRE(a.buttons == 0);
        REQUIRE(b.buttons == 0);
    }
}

TEST_CASE("bots: wheel keys are held the way the bot steers, never against it", "[game][bot]") {
    // Two wheels: key 1 rolls them right, key 2 rolls them left.
    Blueprint bp;
    for (const u32 socket : {5u, 7u}) {
        i32 node = NO_NODE;
        REQUIRE(AddPart(bp, CORE_PARENT, socket, PartType::Wheel, &node) == EditResult::Ok);
        bp.nodes[static_cast<u32>(node)].bind[0] = 1;
        bp.nodes[static_cast<u32>(node)].bind[1] = -1;
    }
    ContestSetup s;
    s.contest = ContestType::Bridge;
    s.playerCount = 1;
    s.designs[0] = bp;
    s.seed = 3;
    auto arena = CreateContestArena(CreateDefaultTuning(), s);
    StartContest(*arena);
    BotBrain bot = MakeBot(BotType::Utility, 0, 3);
    u32 rightward = 0;
    u32 withSteer = 0;
    u32 againstSteer = 0;
    for (int i = 0; i < 240; ++i) {
        const InputFrame f = ThinkBot(arena->world, bot, 1.0f / 60.0f);
        if (f.moveX > 0) {
            ++rightward;
            withSteer += (f.buttons & GetActionButton(0)) != 0 ? 1u : 0u;
            againstSteer += (f.buttons & GetActionButton(1)) != 0 ? 1u : 0u;
        }
        arena->Step(std::span<const InputFrame>(&f, 1));
    }
    REQUIRE(rightward > 200);
    CHECK(withSteer == rightward);
    CHECK(againstSteer == 0);
}

TEST_CASE("bots: the same seed makes the same match", "[game][bot][determinism]") {
    const Result a = PlayContest(ContestType::Heist, {1, 0, 1, 0}, 4, 20, true, 11);
    const Result b = PlayContest(ContestType::Heist, {1, 0, 1, 0}, 4, 20, true, 11);
    REQUIRE(a.goals == b.goals);
    REQUIRE(a.falls == b.falls);
    REQUIRE(a.time == b.time);
}

TEST_CASE("bots: a sloppy bot looks at the arena only every reaction time", "[game][bot]") {
    ContestSetup s;
    s.contest = ContestType::Bridge;
    s.playerCount = 1;
    auto arena = CreateContestArena(CreateDefaultTuning(), s);
    StartContest(*arena);
    BotBrain sloppy = MakeBot(BotType::Sloppy, 0, 3);
    const f32 dt = 1.0f / 60.0f;
    std::vector<u32> looks; // ticks where it re-thought (its wait went back up)
    f32 wait = sloppy.moveTime;
    for (u32 tick = 0; tick < 120; ++tick) {
        ThinkBot(arena->world, sloppy, dt);
        if (sloppy.moveTime > wait) {
            looks.push_back(tick);
        }
        wait = sloppy.moveTime;
    }
    REQUIRE(looks.size() >= 7); // 120 ticks / 15-tick looks, plus the first
    REQUIRE(looks.size() <= 9);
    for (std::size_t i = 1; i < looks.size(); ++i) {
        REQUIRE(looks[i] - looks[i - 1] >= 14);
        REQUIRE(looks[i] - looks[i - 1] <= 16);
    }
}

namespace {

Blueprint FindArchetype(const char* name) {
    for (const Archetype& a : CreateBuiltinArchetypes()) {
        if (a.name == name) {
            return a.blueprint;
        }
    }
    FAIL("no archetype " << name);
    return Blueprint{};
}

// What seat 0's claws are doing this tick.
struct ClawState {
    bool isClosed = false;
    bool isHoldingRival = false;
    bool isHoldingOther = false;
};
ClawState ReadClaws(ecs::World& w, u8 player) {
    ClawState s;
    const Contestant* c = FindContestant(w, player);
    if (c == nullptr || !w.IsAlive(c->rig)) {
        return s;
    }
    w.Query<RigPart, Grip>().Each([&](ecs::Entity, const RigPart& p, const Grip& g) {
        if (p.owner != c->rig) {
            return;
        }
        s.isClosed = s.isClosed || g.isClosed != 0;
        if (B2_IS_NON_NULL(g.joint) && b2Joint_IsValid(g.joint)) {
            ecs::Entity e = physics::GetBodyEntity(b2Joint_GetBodyB(g.joint));
            if (const RigPart* held = w.IsAlive(e) ? w.Get<RigPart>(e) : nullptr) {
                e = held->owner;
            }
            const Rig* rig = w.IsAlive(e) ? w.Get<Rig>(e) : nullptr;
            (rig != nullptr && rig->player != player ? s.isHoldingRival : s.isHoldingOther) = true;
        }
    });
    return s;
}

} // namespace

TEST_CASE("bots: a grabber grabs rivals in the sumo ring and never stays shut on the floor", "[game][bot]") {
    u32 holding = 0;
    u32 longestEmpty = 0;
    u32 longestOther = 0;
    for (u64 seed = 1; seed <= 3; ++seed) {
        ContestSetup s;
        s.contest = ContestType::Sumo;
        s.playerCount = 2;
        s.designs[0] = FindArchetype("grabber");
        s.designs[1] = CreateStarterBlueprint(1);
        s.seed = seed;
        auto arena = CreateContestArena(CreateDefaultTuning(), s);
        StartContest(*arena);
        BotBrain bot = MakeBot(BotType::Utility, 0, seed);
        std::array<InputFrame, 2> frames{};
        u32 empty = 0;
        u32 other = 0;
        for (u32 t = 0; t < 20 * 60 && !IsContestOver(*arena); ++t) {
            frames[0] = ThinkBot(arena->world, bot, 1.0f / 60.0f);
            arena->Step(frames);
            const ClawState c = ReadClaws(arena->world, 0);
            holding += c.isHoldingRival ? 1u : 0u;
            empty = c.isClosed && !c.isHoldingRival && !c.isHoldingOther ? empty + 1 : 0;
            other = c.isHoldingOther ? other + 1 : 0;
            longestEmpty = std::max(longestEmpty, empty);
            longestOther = std::max(longestOther, other);
        }
    }
    REQUIRE(holding > 0); // it does get hold of the rival
    // Shut on nothing, or on the floor or debris: it opens again within a few ticks of the
    // limit (a toggle takes a release and a fresh press).
    REQUIRE(longestEmpty <= 30);
    REQUIRE(longestOther <= 30);
}

TEST_CASE("bots: a bot builds its pool's best design for the contest that fits the budget", "[game][bot]") {
    const Tuning t = CreateDefaultTuning();
    const Coupon none{};
    // Pool 3 is prankster + pogo: prankster (49% of sumos, costs 7) when it can pay for it.
    const BotDesign rich = CreateBotDesign(3, 0, ContestType::Sumo, 12.0f, none, t);
    REQUIRE_FALSE(rich.isTrimmed);
    REQUIRE(rich.optionIndex == 1);
    REQUIRE(ComputeTotalCost(rich.design, t) == ComputeTotalCost(FindArchetype("prankster"), t));
    // On 6 it settles for something it can afford, whole.
    const BotDesign poor = CreateBotDesign(3, 0, ContestType::Sumo, 6.0f, none, t);
    REQUIRE_FALSE(poor.isTrimmed);
    REQUIRE(ComputeCostWithCoupon(poor.design, t, none) <= 6.0f);
    REQUIRE(poor.winRate < rich.winRate);
    // A glove coupon takes 2 off the prankster's glove, which brings it within 6.
    const BotDesign coupon = CreateBotDesign(3, 0, ContestType::Sumo, 6.0f, Coupon{PartType::Glove, 0}, t);
    REQUIRE(coupon.optionIndex == 1);
    REQUIRE(ComputeCostWithCoupon(coupon.design, t, Coupon{PartType::Glove, 0}) <= 6.0f);
    // Built three times already, it counts 30 points less and the pool's other options win.
    const BotDesign repeat = CreateBotDesign(3, 0, ContestType::Sumo, 12.0f, none, t, PoolUse{0, 3, 0});
    REQUIRE(repeat.optionIndex != 1);
    // On 2 nothing fits: the best design is cut down to the budget.
    const BotDesign broke = CreateBotDesign(3, 0, ContestType::Sumo, 2.0f, none, t);
    REQUIRE(broke.isTrimmed);
    REQUIRE(ComputeCostWithCoupon(broke.design, t, none) <= 2.0f);
    REQUIRE(IsValidBlueprint(broke.design, MAX_PARTS));
}

TEST_CASE("bots: trimming a design drops the dearest leaves and keeps the wheels", "[game][bot]") {
    const Tuning t = CreateDefaultTuning();
    const Blueprint rocket = FindArchetype("rocket"); // 2 wheels, 2 thrusters, a balloon: 7
    const Blueprint trimmed = TrimToBudget(rocket, 3.0f, t, Coupon{});
    REQUIRE(ComputeTotalCost(trimmed, t) <= 3.0f);
    REQUIRE(IsValidBlueprint(trimmed, MAX_PARTS));
    u32 wheels = 0;
    for (u32 i = 0; i < trimmed.count; ++i) {
        wheels += trimmed.nodes[i].type == PartType::Wheel ? 1u : 0u;
    }
    REQUIRE(wheels == 2);
    REQUIRE(TrimToBudget(rocket, 0.0f, t, Coupon{}).count == 0);
    REQUIRE(TrimToBudget(rocket, 7.0f, t, Coupon{}).count == rocket.count); // already fits
}
