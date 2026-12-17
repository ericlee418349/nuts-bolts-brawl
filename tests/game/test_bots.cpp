#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <vector>

#include "blueprint/archetypes.hpp"
#include "blueprint/blueprint.hpp"
#include "bot/bot.hpp"
#include "bot/bot_design.hpp"
#include "event/events.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_components.hpp"

#include "arena/event_arena.hpp"
#include "blueprint/starter_blueprint.hpp"
#include "sandbox/sandbox_level.hpp"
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
    bool over = false;
    f32 time = 0;
};

// kinds[p] < 0: idle player.
Result play(EventId id, std::array<int, 4> kinds, u32 players, u32 seconds, bool starters, u64 seed = 3) {
    EventSetup s;
    s.id = id;
    s.players = players;
    for (u32 p = 0; p < players; ++p) {
        s.designs[p] = starters ? starterBlueprint(p) : Blueprint{};
    }
    s.seed = seed;
    // The test's own limit decides how long they play, not the event clock or the finish rush.
    Tuning tuning = defaultTuning();
    tuning.durations.event = std::max(tuning.durations.event, static_cast<f32>(seconds));
    tuning.durations.finishRush = tuning.durations.event;
    auto arena = createEventArena(tuning, s);
    startEvent(*arena);
    std::vector<BotBrain> bots;
    bots.reserve(players);
    for (u32 p = 0; p < players; ++p) {
        bots.push_back(makeBot(kinds[p] == 1 ? BotKind::Utility : BotKind::Masher, static_cast<u8>(p), seed));
    }
    std::array<InputFrame, 4> frames{};
    Result r;
    for (u32 t = 0; t < seconds * 60 && !eventOver(*arena); ++t) {
        for (u32 p = 0; p < players; ++p) {
            frames[p] = kinds[p] < 0 ? InputFrame{} : botThink(arena->world, bots[p], 1.0f / 60.0f);
        }
        arena->step(std::span<const InputFrame>(frames.data(), players));
    }
    for (u32 p = 0; p < players; ++p) {
        const Contestant& c = *findContestant(arena->world, static_cast<u8>(p));
        r.progress[p] = c.progress;
        r.kos[p] = c.kos;
        r.goals[p] = c.goals;
        r.falls[p] = c.falls;
        r.eliminated += c.eliminated;
    }
    r.over = eventOver(*arena);
    r.time = eventClock(arena->world).time;
    return r;
}

} // namespace

f32 mean(const std::array<f32, 4>& v) {
    return (v[0] + v[1] + v[2] + v[3]) * 0.25f;
}

TEST_CASE("bots: utility bots get much further over the bridge than mashers or idlers", "[game][bot]") {
    for (const bool starters : {false, true}) {
        const Result idle = play(EventId::Bridge, {-1, -1, -1, -1}, 4, 40, starters);
        const Result mash = play(EventId::Bridge, {0, 0, 0, 0}, 4, 40, starters);
        const Result util = play(EventId::Bridge, {1, 1, 1, 1}, 4, 40, starters);
        INFO("starters " << starters << ": idle " << mean(idle.progress) << " mash " << mean(mash.progress)
                         << " util " << mean(util.progress));
        REQUIRE(mean(util.progress) > mean(mash.progress) + 20.0f);
        REQUIRE(mean(mash.progress) > mean(idle.progress));
        for (const f32 p : util.progress) {
            REQUIRE(p > 40.0f); // every utility bot clears the first gap and the conveyor
        }
    }
}

TEST_CASE("bots: four utility bots finish a ring match by knockouts", "[game][bot]") {
    const Result r = play(EventId::Ring, {1, 1, 1, 1}, 4, 90, true);
    REQUIRE(r.over);
    REQUIRE(r.eliminated == 3);
    REQUIRE(r.kos[0] + r.kos[1] + r.kos[2] + r.kos[3] >= 3);
}

TEST_CASE("bots: utility bots score in the heist", "[game][bot]") {
    const Result r = play(EventId::Heist, {1, 1, 1, 1}, 4, 60, false);
    REQUIRE(r.goals[0] + r.goals[1] + r.goals[2] + r.goals[3] >= 2);
}

TEST_CASE("bots: nothing is pressed before the event starts", "[game][bot]") {
    EventSetup s;
    s.players = 2;
    auto arena = createEventArena(defaultTuning(), s);
    BotBrain utility = makeBot(BotKind::Utility, 0, 1);
    BotBrain masher = makeBot(BotKind::Masher, 1, 1);
    for (int i = 0; i < 30; ++i) {
        const InputFrame a = botThink(arena->world, utility, 1.0f / 60.0f);
        const InputFrame b = botThink(arena->world, masher, 1.0f / 60.0f);
        REQUIRE(a.moveX == 0);
        REQUIRE(a.buttons == 0);
        REQUIRE(b.buttons == 0);
    }
}

TEST_CASE("bots: wheel keys are held the way the bot steers, never against it", "[game][bot]") {
    // Two wheels: key 1 rolls them right, key 2 rolls them left.
    Blueprint bp;
    for (const u32 socket : {5u, 7u}) {
        i32 node = kNoNode;
        REQUIRE(addPart(bp, kCoreParent, socket, PartType::Wheel, &node) == EditResult::Ok);
        bp.nodes[static_cast<u32>(node)].bind[0] = 1;
        bp.nodes[static_cast<u32>(node)].bind[1] = -1;
    }
    EventSetup s;
    s.id = EventId::Bridge;
    s.players = 1;
    s.designs[0] = bp;
    s.seed = 3;
    auto arena = createEventArena(defaultTuning(), s);
    startEvent(*arena);
    BotBrain bot = makeBot(BotKind::Utility, 0, 3);
    u32 rightward = 0;
    u32 withSteer = 0;
    u32 againstSteer = 0;
    for (int i = 0; i < 240; ++i) {
        const InputFrame f = botThink(arena->world, bot, 1.0f / 60.0f);
        if (f.moveX > 0) {
            ++rightward;
            withSteer += (f.buttons & actionButton(0)) != 0 ? 1u : 0u;
            againstSteer += (f.buttons & actionButton(1)) != 0 ? 1u : 0u;
        }
        arena->step(std::span<const InputFrame>(&f, 1));
    }
    REQUIRE(rightward > 200);
    CHECK(withSteer == rightward);
    CHECK(againstSteer == 0);
}

TEST_CASE("bots: the same seed makes the same match", "[game][bot][determinism]") {
    const Result a = play(EventId::Heist, {1, 0, 1, 0}, 4, 20, true, 11);
    const Result b = play(EventId::Heist, {1, 0, 1, 0}, 4, 20, true, 11);
    REQUIRE(a.goals == b.goals);
    REQUIRE(a.falls == b.falls);
    REQUIRE(a.time == b.time);
}

TEST_CASE("bots: a sloppy bot looks at the arena only every reaction time", "[game][bot]") {
    EventSetup s;
    s.id = EventId::Bridge;
    s.players = 1;
    auto arena = createEventArena(defaultTuning(), s);
    startEvent(*arena);
    BotBrain sloppy = makeBot(BotKind::Sloppy, 0, 3);
    const f32 dt = 1.0f / 60.0f;
    std::vector<u32> looks; // ticks where it re-thought (its wait went back up)
    f32 wait = sloppy.moveTime;
    for (u32 tick = 0; tick < 120; ++tick) {
        botThink(arena->world, sloppy, dt);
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

Blueprint archetype(const char* name) {
    for (const Archetype& a : builtinArchetypes()) {
        if (a.name == name) {
            return a.blueprint;
        }
    }
    FAIL("no archetype " << name);
    return Blueprint{};
}

// What seat 0's claws are doing this tick.
struct ClawState {
    bool closed = false;
    bool holdsRival = false;
    bool holdsOther = false;
};
ClawState clawsOf(ecs::World& w, u8 player) {
    ClawState s;
    const Contestant* c = findContestant(w, player);
    if (c == nullptr || !w.alive(c->rig)) {
        return s;
    }
    w.query<RigPart, Grip>().each([&](ecs::Entity, const RigPart& p, const Grip& g) {
        if (p.owner != c->rig) {
            return;
        }
        s.closed = s.closed || g.closed != 0;
        if (B2_IS_NON_NULL(g.joint) && b2Joint_IsValid(g.joint)) {
            ecs::Entity e = physics::entityOf(b2Joint_GetBodyB(g.joint));
            if (const RigPart* held = w.alive(e) ? w.get<RigPart>(e) : nullptr) {
                e = held->owner;
            }
            const Rig* rig = w.alive(e) ? w.get<Rig>(e) : nullptr;
            (rig != nullptr && rig->player != player ? s.holdsRival : s.holdsOther) = true;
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
        EventSetup s;
        s.id = EventId::Sumo;
        s.players = 2;
        s.designs[0] = archetype("grabber");
        s.designs[1] = starterBlueprint(1);
        s.seed = seed;
        auto arena = createEventArena(defaultTuning(), s);
        startEvent(*arena);
        BotBrain bot = makeBot(BotKind::Utility, 0, seed);
        std::array<InputFrame, 2> frames{};
        u32 empty = 0;
        u32 other = 0;
        for (u32 t = 0; t < 20 * 60 && !eventOver(*arena); ++t) {
            frames[0] = botThink(arena->world, bot, 1.0f / 60.0f);
            arena->step(frames);
            const ClawState c = clawsOf(arena->world, 0);
            holding += c.holdsRival ? 1u : 0u;
            empty = c.closed && !c.holdsRival && !c.holdsOther ? empty + 1 : 0;
            other = c.holdsOther ? other + 1 : 0;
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

TEST_CASE("bots: a bot builds its pool's best design for the event that fits the budget", "[game][bot]") {
    const Tuning t = defaultTuning();
    const Coupon none{};
    // Pool 3 is prankster + pogo: prankster (49% of sumos, costs 7) when it can pay for it.
    const BotDesign rich = botDesign(3, 0, EventId::Sumo, 12.0f, none, t);
    REQUIRE_FALSE(rich.trimmed);
    REQUIRE(rich.option == 1);
    REQUIRE(totalCost(rich.design, t) == totalCost(archetype("prankster"), t));
    // On 6 it settles for something it can afford, whole.
    const BotDesign poor = botDesign(3, 0, EventId::Sumo, 6.0f, none, t);
    REQUIRE_FALSE(poor.trimmed);
    REQUIRE(costWithCoupon(poor.design, t, none) <= 6.0f);
    REQUIRE(poor.winRate < rich.winRate);
    // A glove coupon takes 2 off the prankster's glove, which brings it within 6.
    const BotDesign coupon = botDesign(3, 0, EventId::Sumo, 6.0f, Coupon{PartType::Glove, 0}, t);
    REQUIRE(coupon.option == 1);
    REQUIRE(costWithCoupon(coupon.design, t, Coupon{PartType::Glove, 0}) <= 6.0f);
    // Built three times already, it counts 30 points less and the pool's other options win.
    const BotDesign repeat = botDesign(3, 0, EventId::Sumo, 12.0f, none, t, PoolUse{0, 3, 0});
    REQUIRE(repeat.option != 1);
    // On 2 nothing fits: the best design is cut down to the budget.
    const BotDesign broke = botDesign(3, 0, EventId::Sumo, 2.0f, none, t);
    REQUIRE(broke.trimmed);
    REQUIRE(costWithCoupon(broke.design, t, none) <= 2.0f);
    REQUIRE(validate(broke.design, kMaxParts));
}

TEST_CASE("bots: trimming a design drops the dearest leaves and keeps the wheels", "[game][bot]") {
    const Tuning t = defaultTuning();
    const Blueprint rocket = archetype("rocket"); // 2 wheels, 2 thrusters, a balloon: 7
    const Blueprint trimmed = trimToBudget(rocket, 3.0f, t, Coupon{});
    REQUIRE(totalCost(trimmed, t) <= 3.0f);
    REQUIRE(validate(trimmed, kMaxParts));
    u32 wheels = 0;
    for (u32 i = 0; i < trimmed.count; ++i) {
        wheels += trimmed.nodes[i].type == PartType::Wheel ? 1u : 0u;
    }
    REQUIRE(wheels == 2);
    REQUIRE(trimToBudget(rocket, 0.0f, t, Coupon{}).count == 0);
    REQUIRE(trimToBudget(rocket, 7.0f, t, Coupon{}).count == rocket.count); // already fits
}
