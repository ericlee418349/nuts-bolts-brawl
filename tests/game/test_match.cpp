#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

#include "arena/event_arena.hpp"
#include "blueprint/starter_blueprint.hpp"
#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "match/autopilot.hpp"
#include "match/match.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_assembly.hpp"
#include "rig/rig_components.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

// Steps with the given frames until the phase is reached (or the tick budget runs out).
bool runUntil(MatchFlow& m, MatchPhase phase, std::array<InputFrame, 4> frames = {},
              u64 limit = u64{60} * 300) {
    for (u64 i = 0; i < limit && m.state().phase != phase; ++i) {
        m.step(frames);
    }
    return m.state().phase == phase;
}

// A bots-only match at its first market, with the first picker handed to a person (bots
// wait a moment before they pick, so the turn is still open). Returns the picker.
u8 putPersonFirst(MatchFlow& m) {
    REQUIRE(runUntil(m, MatchPhase::Market));
    const MarketState& mk = ecs::getSingleton<MarketState>(m.world);
    REQUIRE(mk.turnIndex == 0);
    const u8 picker = mk.order[0];
    m.getPlayer(picker).isHuman = 1;
    return picker;
}

// Whether seat p is driven by a BotBrain.
bool hasBrain(MatchFlow& m, u32 p) {
    bool isFound = false;
    m.world.query<MatchPlayer, BotBrain>().each(
        [&](ecs::Entity, MatchPlayer& mp, BotBrain&) { isFound = isFound || mp.player == p; });
    return isFound;
}

} // namespace

TEST_CASE("match: a bots-only match plays every contest and scores every placing and title",
          "[game][match]") {
    const Tuning t = createDefaultTuning();
    const MatchSummary s = runHeadlessMatch(t, 5);
    REQUIRE_FALSE(s.hasTimedOut);
    REQUIRE(s.rounds == kDefaultRounds);
    // Ties share the better place, so a round hands out at least the points of four places.
    const u32 perRound = static_cast<u32>(t.placementPoints[0] + t.placementPoints[1] + t.placementPoints[2] +
                                          t.placementPoints[3]);
    REQUIRE(s.placed >= perRound * kDefaultRounds);
    REQUIRE(static_cast<u32>(s.scores[0] + s.scores[1] + s.scores[2] + s.scores[3]) ==
            s.placed + s.awards * static_cast<u32>(t.awardPoints));
    REQUIRE(s.awards > 0);
    // Three different contests drawn from all of them.
    std::array<int, kContestCount> seen{};
    for (u32 r = 0; r < s.rounds; ++r) {
        ++seen[static_cast<u32>(s.order[r])];
    }
    for (const int n : seen) {
        REQUIRE(n <= 1);
    }
}

TEST_CASE("match: the same seed plays the same match", "[game][match][determinism]") {
    const Tuning t = createDefaultTuning();
    const MatchSummary a = runHeadlessMatch(t, 9);
    const MatchSummary b = runHeadlessMatch(t, 9);
    REQUIRE(a.scores == b.scores);
    REQUIRE(a.hash == b.hash);
    REQUIRE(a.ticks == b.ticks);
    const MatchSummary c = runHeadlessMatch(t, 10);
    REQUIRE(c.hash != a.hash);
}

TEST_CASE("match: the person plays seat 1 and computers take the other seats", "[game][match]") {
    MatchFlow m(createDefaultTuning(), MatchOptions{});
    REQUIRE(m.state().phase == MatchPhase::Brief); // no lobby to join: straight to the contest card
    REQUIRE(m.getPlayer(kHumanSeat).isHuman == 1);
    u32 bots = 0;
    m.world.query<MatchPlayer, BotBrain>().each([&](ecs::Entity, const MatchPlayer& mp, const BotBrain&) {
        REQUIRE(mp.player != kHumanSeat);
        REQUIRE(mp.isHuman == 0);
        ++bots;
    });
    REQUIRE(bots == 3);
}

TEST_CASE("match: bench clicks reach the person's bench and ready ends the build", "[game][match]") {
    MatchFlow m(createDefaultTuning(), MatchOptions{});
    m.pushCommand(MatchCommand{MatchCommandType::Ready}); // start from the first template
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Build);
    BuildBench& bench = *m.stage().bench;
    const BenchPlayer& bp = *bench.world.get<BenchPlayer>(bench.getPlayerEntity(kHumanSeat));
    m.pushCommand(MatchCommand{MatchCommandType::Bench, 0, BenchCommand{BenchCommandType::SelectSocket, 1}});
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(bp.hasSelection == 1);
    REQUIRE(bp.cursor == 1);
    // Driving the test rig is only driving: a stray key never ends the build.
    InputFrame keys{};
    keys.moveY = 127;
    keys.buttons = static_cast<u8>(getActionButton(0) | kButtonJump);
    m.step(std::array<InputFrame, 4>{keys});
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Build);
    m.pushCommand(MatchCommand{MatchCommandType::Ready});
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Countdown);
    REQUIRE(m.stage().bench == nullptr);
    REQUIRE(m.stage().arena != nullptr);
}

TEST_CASE("brief: round one offers three affordable templates for the contest", "[game][match]") {
    const Tuning t = createDefaultTuning();
    MatchFlow m(t, MatchOptions{});
    const BriefOptions o = createBriefOptions(m.world, kHumanSeat);
    REQUIRE(o.count == 3);
    constexpr std::array<std::array<const char*, 3>, kContestCount> kExpected{{
        {"speedster", "rocket", "pogo"},
        {"bruiser", "blender", "prankster"},
        {"rocket", "grabber", "speedster"},
        {"bruiser", "crawler", "blender"},
        {"magneto", "crawler", "rocket"},
    }};
    const auto& names = kExpected[static_cast<u32>(m.state().order[0])];
    for (u32 i = 0; i < o.count; ++i) {
        REQUIRE_FALSE(o.items[i].isLastRoundRig);
        REQUIRE(std::string(o.items[i].name) == names[i]);
        REQUIRE(o.items[i].design.count > 0);
        REQUIRE(computeTotalCost(o.items[i].design, t) <= t.budget.initial);
    }
}

TEST_CASE("brief: later rounds offer keep plus two templates", "[game][match]") {
    MatchFlow m(createDefaultTuning(), MatchOptions{});
    m.state().round = 1;
    m.getPlayer(kHumanSeat).design = createStarterBlueprint(1);
    const BriefOptions o = createBriefOptions(m.world, kHumanSeat);
    REQUIRE(o.count == 3);
    REQUIRE(o.items[0].isLastRoundRig);
    REQUIRE(o.items[0].design.count == createStarterBlueprint(1).count);
    REQUIRE_FALSE(o.items[1].isLastRoundRig);
    REQUIRE_FALSE(o.items[2].isLastRoundRig);
}

TEST_CASE("brief offers only affordable designs", "[game][match]") {
    const Tuning t = createDefaultTuning();
    MatchFlow m(t, MatchOptions{});
    m.getPlayer(kHumanSeat).budget = 5.0f;
    const BriefOptions o = createBriefOptions(m.world, kHumanSeat);
    REQUIRE(o.count == 3); // other templates fill the places of those too dear
    for (u32 i = 0; i < o.count; ++i) {
        REQUIRE(computeTotalCost(o.items[i].design, t) <= 5.0f);
    }
    m.getPlayer(kHumanSeat).budget = 0.0f;
    REQUIRE(createBriefOptions(m.world, kHumanSeat).count == 0);
    m.pushCommand(MatchCommand{MatchCommandType::Ready}); // still lets the person build
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Build);
}

TEST_CASE("brief: choose then ready sets the design and opens the build", "[game][match]") {
    MatchFlow m(createDefaultTuning(), MatchOptions{});
    const BriefOptions o = createBriefOptions(m.world, kHumanSeat);
    m.pushCommand(MatchCommand{MatchCommandType::Choose, 2});
    m.pushCommand(MatchCommand{MatchCommandType::Choose, 7}); // no such option: ignored
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.getPlayer(kHumanSeat).choiceIndex == 2);
    REQUIRE(m.state().phase == MatchPhase::Brief);
    m.pushCommand(MatchCommand{MatchCommandType::Ready});
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Build);
    REQUIRE(m.getPlayer(kHumanSeat).design.count == o.items[2].design.count);
    BuildBench& bench = *m.stage().bench;
    REQUIRE(bench.world.get<BenchPlayer>(bench.getPlayerEntity(kHumanSeat))->design.count ==
            o.items[2].design.count);
}

TEST_CASE("enter on the brief confirms once", "[game][match]") {
    MatchFlow m(createDefaultTuning(), MatchOptions{});
    m.pushCommand(MatchCommand{MatchCommandType::Ready});
    m.pushCommand(MatchCommand{MatchCommandType::Ready}); // a second press in the same tick
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Build);
    REQUIRE(m.getPlayer(kHumanSeat).isReady == 0); // the build still waits for its own ready
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Build);
}

TEST_CASE("brief: a bots-only match passes through in one tick", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    MatchFlow m(createDefaultTuning(), o);
    REQUIRE(m.state().phase == MatchPhase::Build); // the brief went by at once
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Countdown); // every bot is ready
}

TEST_CASE("build: with a person the build waits for ready however long it takes", "[game][match]") {
    MatchFlow m(createDefaultTuning(), MatchOptions{});
    m.pushCommand(MatchCommand{MatchCommandType::Ready});
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Build);
    for (u32 i = 0; i < 60u * 90u; ++i) { // longer than the old 60 s limit
        m.step(std::array<InputFrame, 4>{});
    }
    REQUIRE(m.state().phase == MatchPhase::Build);
    m.pushCommand(MatchCommand{MatchCommandType::Ready});
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Countdown);
}

TEST_CASE("match: a command lasts one tick, whatever the phase", "[game][match]") {
    MatchFlow m(createDefaultTuning(), MatchOptions{});
    m.pushCommand(MatchCommand{MatchCommandType::Continue}); // means nothing on the contest card
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(ecs::getSingleton<MatchCommands>(m.world).count == 0);
    for (u32 i = 0; i < 20; ++i) {
        m.pushCommand(MatchCommand{MatchCommandType::Pass});
    }
    REQUIRE(ecs::getSingleton<MatchCommands>(m.world).count ==
            ecs::getSingleton<MatchCommands>(m.world).items.size());
}

TEST_CASE("match: the budget grows every round and broken parts stay broken", "[game][match]") {
    Tuning t = createDefaultTuning();
    t.autoPickupDelay = 1e6f; // the bot must not take its part back before the round ends
    MatchOptions o;
    o.isBotsOnly = true;
    MatchFlow m(t, o);
    REQUIRE(runUntil(m, MatchPhase::Play));
    REQUIRE(m.getPlayer(0).budget == t.budget.initial);
    // Knock a part off seat 2's rig, then let the round finish.
    Arena& arena = *m.stage().arena;
    ecs::Entity part{};
    arena.world.query<RigPart>(ecs::Without<Debris>{}).each([&](ecs::Entity e, const RigPart& p) {
        const Rig* rig = arena.world.get<Rig>(p.owner);
        if (rig != nullptr && rig->player == 2 && p.node == 0) {
            part = e;
        }
    });
    REQUIRE_FALSE(part.isNull());
    const u8 before = arena.world.get<RigDesign>(arena.world.get<RigPart>(part)->owner)->blueprint.count;
    detachPart(arena.world, part);
    REQUIRE(runUntil(m, MatchPhase::Results));
    REQUIRE(m.getPlayer(2).design.count < before);
    REQUIRE(runUntil(m, MatchPhase::Build));
    REQUIRE(m.getPlayer(0).budget == t.budget.initial + t.budget.perRound);
}

TEST_CASE("match: the autopilot plays the person's match through", "[game][match]") {
    MatchOptions o;
    o.rounds = 2;
    MatchFlow m(createDefaultTuning(), o);
    Autopilot pilot = makeAutopilot(o.seed);
    const f32 dt = 1.0f / createDefaultTuning().physics.tickHz;
    std::array<InputFrame, 4> frames{};
    bool hasPlayed = false;
    bool hasShopped = false;
    u8 tray = 0;
    for (u64 i = 0; i < u64{60} * 60 * 10 && pilot.isFinished == 0; ++i) {
        frames = thinkAutopilot(pilot, m, dt);
        m.step(frames);
        hasPlayed = hasPlayed || m.state().phase == MatchPhase::Play;
        hasShopped = hasShopped || m.state().phase == MatchPhase::Market;
        if (m.stage().bench != nullptr) {
            BuildBench& bench = *m.stage().bench;
            tray = std::max(tray, bench.world.get<BenchPlayer>(bench.getPlayerEntity(kHumanSeat))->trayPage);
        }
    }
    REQUIRE(pilot.isFinished != 0); // it left the final standings by itself
    REQUIRE(hasPlayed);
    REQUIRE(hasShopped);
    REQUIRE(tray == 1); // the first bench showed the second tray tab
}

TEST_CASE("match: the first round never has a mutator, later ones may", "[game][match]") {
    Tuning t = createDefaultTuning();
    t.mutators.chance = 1.0f;
    MatchOptions o;
    o.isBotsOnly = true;
    o.rounds = 2;
    MatchFlow m(t, o);
    REQUIRE(runUntil(m, MatchPhase::Countdown));
    REQUIRE(getContestClock(m.stage().arena->world).mutator == Mutator::None);
    REQUIRE(runUntil(m, MatchPhase::Market));
    REQUIRE(runUntil(m, MatchPhase::Countdown));
    REQUIRE(m.state().round == 1);
    REQUIRE(getContestClock(m.stage().arena->world).mutator != Mutator::None);
}

TEST_CASE("match: the first finisher cuts the clock to the finish rush", "[game][match]") {
    const Tuning t = createDefaultTuning();
    MatchOptions o;
    o.isBotsOnly = true;
    MatchFlow m(t, o);
    REQUIRE(runUntil(m, MatchPhase::Play));
    REQUIRE(m.state().timer > t.durations.finishRush + 1.0f);
    ContestClock& clock = getContestClock(m.stage().arena->world);
    clock.firstFinishTime = clock.time; // someone crosses the line now
    m.step({});
    REQUIRE(m.state().timer <= t.durations.finishRush);
}

TEST_CASE("match: bots never press for a person's seat", "[game][match]") {
    MatchFlow m(createDefaultTuning(), MatchOptions{});
    m.pushCommand(MatchCommand{MatchCommandType::Ready}); // start from the first template
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Build);
    m.pushCommand(MatchCommand{MatchCommandType::Ready}); // and race it as it is
    REQUIRE(runUntil(m, MatchPhase::Play));
    InputFrame right{};
    right.moveX = 127;
    bool hasBotPressed = false;
    Arena& arena = *m.stage().arena;
    const f32 x0 = arena.world.get<physics::Pose>(findContestant(arena.world, 0)->rig)->position.x;
    for (int i = 0; i < 120 && m.state().phase == MatchPhase::Play; ++i) {
        m.step(std::array<InputFrame, 4>{right});
        const MatchFrames& f = ecs::getSingleton<MatchFrames>(m.world);
        REQUIRE(f.frames[0].moveX == 0); // the person's seat has no bot frame
        REQUIRE(f.frames[0].buttons == 0);
        hasBotPressed = hasBotPressed || f.frames[1].moveX != 0 || f.frames[2].moveX != 0;
    }
    REQUIRE(hasBotPressed);
    const Contestant* c = findContestant(arena.world, 0);
    if (arena.world.isAlive(c->rig)) {
        REQUIRE(arena.world.get<physics::Pose>(c->rig)->position.x != x0);
    }
}

TEST_CASE("match: the final standings order seats by score", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    MatchFlow m(createDefaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Final, {}, 60ull * 60ull * 20ull));
    const Ranking r = m.computeStandings();
    REQUIRE(r.count == m.playerCount());
    for (u32 i = 0; i + 1 < r.count; ++i) {
        REQUIRE(m.getPlayer(r.order[i]).score >= m.getPlayer(r.order[i + 1]).score);
        REQUIRE(r.place[i] <= r.place[i + 1]);
    }
}

TEST_CASE("match: goals and knockouts reach the announcement feed", "[game][match]") {
    // The first seed whose match opens with the heist.
    MatchOptions o;
    o.isBotsOnly = true;
    std::unique_ptr<MatchFlow> flow;
    for (o.seed = 1; o.seed < 40; ++o.seed) {
        flow = std::make_unique<MatchFlow>(createDefaultTuning(), o);
        REQUIRE(runUntil(*flow, MatchPhase::Play));
        if (getContestClock(flow->stage().arena->world).contest == ContestType::Heist) {
            break;
        }
    }
    MatchFlow& m = *flow;
    REQUIRE(getContestClock(m.stage().arena->world).contest == ContestType::Heist);
    HeistState& h = ecs::getSingleton<HeistState>(m.stage().arena->world);
    h.lastTouchPlayer = 3;
    b2Body_SetTransform(m.stage().arena->world.get<physics::RigidBody>(h.ball)->id, b2Vec2{18.0f, 1.5f},
                        b2Rot_identity);
    const u32 before = ecs::getSingleton<MatchFeed>(m.world).serial;
    m.step({});
    const MatchFeed& feed = ecs::getSingleton<MatchFeed>(m.world);
    REQUIRE(feed.serial == before + 1);
    const Announcement& a = feed.items[feed.serial % feed.items.size()];
    REQUIRE(a.type == GameEventType::Goal);
    REQUIRE(a.player == 3);
}

TEST_CASE("match: a one-round match goes straight to the final standings", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.rounds = 1;
    MatchFlow m(createDefaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Final, {}, 60ull * 60ull * 5ull));
    REQUIRE(m.state().round == 1);
}

TEST_CASE("match: results come straight after the contest and scores are the placing points",
          "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.rounds = 1;
    o.seed = 4;
    MatchFlow m(createDefaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Outro, {}, 60ull * 60ull * 5ull));
    REQUIRE(runUntil(m, MatchPhase::Results, {}, 60ull * 10ull));
    const RoundResult& r = m.state().results[0];
    for (u32 p = 0; p < m.playerCount(); ++p) {
        REQUIRE(m.getPlayer(p).score == r.gains[p]);
    }
}

TEST_CASE("market: the person buys an offer with a click or lets the turn go", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.seed = 3;
    MatchFlow m(createDefaultTuning(), o);
    const u8 picker = putPersonFirst(m);
    const MarketState& mk = ecs::getSingleton<MarketState>(m.world);
    m.pushCommand(MatchCommand{MatchCommandType::Buy, 2});
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(mk.takenBy[2] == picker);
    REQUIRE(m.getPlayer(picker).coupon == mk.offers[2]);
    REQUIRE(mk.turnIndex == 1);
}

TEST_CASE("market: a pass gives the turn away without a coupon", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.seed = 3;
    MatchFlow m(createDefaultTuning(), o);
    const u8 picker = putPersonFirst(m);
    const MarketState& mk = ecs::getSingleton<MarketState>(m.world);
    m.pushCommand(MatchCommand{MatchCommandType::Buy, static_cast<u8>(kMarketOffers)}); // no such offer
    m.pushCommand(MatchCommand{MatchCommandType::Pass});
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(mk.turnIndex == 1);
    REQUIRE(m.getPlayer(picker).coupon == PartType::Count);
    REQUIRE(mk.takenBy == std::array<u8, kMarketOffers>{kNoPlayer, kNoPlayer, kNoPlayer, kNoPlayer});
}

TEST_CASE("match: play again from the final standings starts a new build", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.rounds = 1;
    MatchFlow m(createDefaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Final, {}, 60ull * 60ull * 5ull));
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Final); // waits for the person
    m.getPlayer(kHumanSeat).isHuman = 1;
    m.pushCommand(MatchCommand{MatchCommandType::Continue});
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Build);
    REQUIRE(m.state().round == 0);
}

TEST_CASE("market: the lowest score picks first, ties from a rotating seat", "[game][match][fairness]") {
    REQUIRE(computeMarketOrder({9, 3, 5, 3}, 4, 0) == std::array<u8, kMaxContestants>{1, 3, 2, 0});
    REQUIRE(computeMarketOrder({2, 1, 0, 0}, 2, 0) == std::array<u8, kMaxContestants>{1, 0, 2, 3});
    // The tie between seats 1 and 3 starts from seat 2 in round 2: seat 3 goes first.
    REQUIRE(computeMarketOrder({9, 3, 5, 3}, 4, 2) == std::array<u8, kMaxContestants>{3, 1, 2, 0});
    REQUIRE(computeMarketOrder({0, 0, 0, 0}, 4, 1) == std::array<u8, kMaxContestants>{1, 2, 3, 0});
}

TEST_CASE("final: ties break on contest points, then share the place", "[game][match][fairness]") {
    // Seats 0 and 2 have 6 each, but seat 2 won its 6 in contests and seat 0 leaned on awards.
    Ranking r = computeFinalRanking({6, 5, 6, 2}, {3, 5, 6, 2}, 4);
    REQUIRE(r.count == 4);
    REQUIRE(r.order == std::array<u8, kMaxContestants>{2, 0, 1, 3});
    REQUIRE(r.place == std::array<u8, kMaxContestants>{0, 1, 2, 3});
    // A full tie shares first place; the seat number never decides it.
    r = computeFinalRanking({6, 6, 6, 6}, {5, 5, 5, 5}, 4);
    REQUIRE(r.place == std::array<u8, kMaxContestants>{0, 0, 0, 0});
    r = computeFinalRanking({4, 7, 7, 1}, {4, 6, 6, 1}, 4);
    REQUIRE(r.order == std::array<u8, kMaxContestants>{1, 2, 0, 3});
    REQUIRE(r.place == std::array<u8, kMaxContestants>{0, 0, 2, 3});
    r = computeFinalRanking({1, 3, 0, 0}, {1, 3, 0, 0}, 2);
    REQUIRE(r.count == 2);
    REQUIRE(r.order[0] == 1);
    // Level on score and contest points: more contest wins first, then the better last contest.
    r = computeFinalRanking({6, 6, 2, 1}, {5, 5, 2, 1}, 4, {0, 1, 0, 0}, {1, 2, 0, 3});
    REQUIRE(r.order[0] == 1);
    REQUIRE(r.place[1] == 1);
    r = computeFinalRanking({6, 6, 2, 1}, {5, 5, 2, 1}, 4, {1, 1, 0, 0}, {2, 1, 0, 3});
    REQUIRE(r.order[0] == 1);
    REQUIRE(r.place[1] == 1);
}

TEST_CASE("market: a coupon takes the discount off the first bought part of its type", "[game][match]") {
    const Tuning t = createDefaultTuning();
    Blueprint bp;
    i32 n = kNoNode;
    REQUIRE(addPart(bp, kCoreParent, 0, PartType::Glove, &n) == EditResult::Ok);
    REQUIRE(addPart(bp, kCoreParent, 4, PartType::Glove, &n) == EditResult::Ok);
    const f32 glove = t.parts[static_cast<u32>(PartType::Glove)].cost;
    REQUIRE(countPaidParts(bp, PartType::Glove) == 2);
    REQUIRE(computeCouponDiscount(bp, t, Coupon{PartType::Glove, 0}) == glove * t.market.discount);
    REQUIRE(computeCouponDiscount(bp, t, Coupon{PartType::Glove, 1}) == glove * t.market.discount);
    REQUIRE(computeCouponDiscount(bp, t, Coupon{PartType::Glove, 2}) == 0.0f); // nothing new bought
    REQUIRE(computeCouponDiscount(bp, t, Coupon{PartType::Wheel, 0}) == 0.0f);
    REQUIRE(computeCouponDiscount(bp, t, Coupon{}) == 0.0f);
    markPartsFree(bp); // picked-up parts were never bought
    REQUIRE(computeCouponDiscount(bp, t, Coupon{PartType::Glove, 0}) == 0.0f);
}

TEST_CASE("awards: ties go to the lower total, zero values win nothing", "[game][match]") {
    std::array<AwardStats, kMaxContestants> stats{};
    stats[0].breaks = 6;
    stats[2].breaks = 6;    // same as P1, but P3 has fewer points
    stats[1].knockouts = 5; // best supporting needs no contest wins...
    stats[1].wins = 1;      // ...so P2 is out
    stats[3].knockouts = 2;
    stats[0].longestAir = 3.0f;
    stats[3].falls = 3;
    const AwardState a = computeAwards(stats, {10, 3, 6, 1}, 4);
    // Nobody dropped anything as a ghost, and the only daredevil (P4) already has a title.
    REQUIRE(a.count == 3);
    REQUIRE(a.awards[0].type == AwardType::MostBroken);
    REQUIRE(a.awards[0].player == 2);
    REQUIRE(a.awards[1].type == AwardType::FrequentFlyer);
    REQUIRE(a.awards[1].player == 0);
    REQUIRE(a.awards[2].type == AwardType::BestSupporting);
    REQUIRE(a.awards[2].player == 3);
    REQUIRE(computeAwards({}, {}, 4).count == 0);
}

TEST_CASE("market: bots buy between contests and spend the discount", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.seed = 3;
    MatchFlow m(createDefaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Market));
    const MarketState& mk = ecs::getSingleton<MarketState>(m.world);
    std::array<u16, kMaxContestants> scores{};
    for (u32 p = 0; p < 4; ++p) {
        scores[p] = m.getPlayer(p).score;
    }
    REQUIRE(mk.order == computeMarketOrder(scores, 4, m.state().round));
    REQUIRE(runUntil(m, MatchPhase::Build));
    u32 coupons = 0;
    for (u32 p = 0; p < 4; ++p) {
        coupons += m.getPlayer(p).coupon != PartType::Count ? 1u : 0u;
    }
    REQUIRE(coupons == kMarketOffers); // one offer per seat: the leader picks too
    REQUIRE(m.getPlayer(mk.order[3]).coupon != PartType::Count);
}

TEST_CASE("awards: a contest winner is never the best supporting player", "[game][match]") {
    for (u64 seed : {1ull, 3ull}) {
        MatchOptions o;
        o.isBotsOnly = true;
        o.seed = seed;
        o.rounds = 1;
        MatchFlow m(createDefaultTuning(), o);
        REQUIRE(runUntil(m, MatchPhase::Final, {}, u64{60} * 200));
        const u8 winner = m.state().results[0].ranking.order[0];
        const AwardState& a = ecs::getSingleton<AwardState>(m.world);
        for (u32 i = 0; i < a.count; ++i) {
            if (a.awards[i].type == AwardType::BestSupporting) {
                REQUIRE(a.awards[i].player != winner);
            }
        }
    }
}

TEST_CASE("awards: Continue shows every title, then moves on", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.seed = 3;
    MatchFlow m(createDefaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Awards));
    m.getPlayer(kHumanSeat).isHuman = 1;
    const AwardState& a = ecs::getSingleton<AwardState>(m.world);
    REQUIRE(a.count > 0);
    m.pushCommand(MatchCommand{MatchCommandType::Continue});
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Awards);
    REQUIRE(a.time >= static_cast<f32>(a.count) * kAwardRevealSeconds);
    m.pushCommand(MatchCommand{MatchCommandType::Continue});
    m.step(std::array<InputFrame, 4>{});
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Final);
}

TEST_CASE("awards: nobody takes more than one title", "[game][match]") {
    std::array<AwardStats, kMaxContestants> stats{};
    AwardStats& top = stats[1]; // tops every list
    top.breaks = 9;
    top.falls = 9;
    top.ghostDrops = 9;
    top.knockouts = 9;
    top.longestAir = 9.0f;
    stats[0].falls = 3;
    stats[2].knockouts = 2;
    stats[3].longestAir = 2.5f;
    const AwardState a = computeAwards(stats, {4, 4, 4, 4}, 4);
    std::array<u32, kMaxContestants> titles{};
    for (u32 i = 0; i < a.count; ++i) {
        ++titles[a.awards[i].player];
    }
    REQUIRE(a.count == 4); // the title only P2 qualified for twice goes to nobody
    REQUIRE(titles[1] == 1);
    REQUIRE(titles[0] == 1);
    REQUIRE(titles[2] == 1);
    REQUIRE(titles[3] == 1);
}

TEST_CASE("awards: an early title goes elsewhere when that hands out more", "[game][match]") {
    std::array<AwardStats, kMaxContestants> stats{};
    stats[0].breaks = 8;
    stats[0].longestAir = 3.0f; // the only flyer
    stats[1].breaks = 5;
    const AwardState a = computeAwards(stats, {4, 4, 4, 4}, 4);
    REQUIRE(a.count == 2);
    REQUIRE(a.awards[0].type == AwardType::MostBroken); // still shown in the listed order
    REQUIRE(a.awards[0].player == 1);
    REQUIRE(a.awards[1].type == AwardType::FrequentFlyer);
    REQUIRE(a.awards[1].player == 0);
}

TEST_CASE("match: a match still running at the tick limit says it timed out", "[game][match]") {
    Tuning t = createDefaultTuning();
    t.physics.tickHz = 10.0f;         // keeps the 30 minutes cheap to simulate
    t.durations.event = 3600.0f;      // the crown heist plays its full hour:
    t.levels.heist.goalsToWin = 0.0f; // no goal count ends it
    u64 seed = 1;                     // the first seed whose match opens with the heist
    while (MatchFlow(t, MatchOptions{.seed = seed}).state().order[0] != ContestType::Heist) {
        ++seed;
    }
    const MatchSummary s = runHeadlessMatch(t, seed);
    REQUIRE(s.hasTimedOut);
    REQUIRE(s.ticks == static_cast<u64>(30.0 * 60.0 * 10.0));
}

TEST_CASE("awards: a value under the kind's minimum wins nothing", "[game][match]") {
    std::array<AwardStats, kMaxContestants> stats{};
    stats[0].longestAir = 2.3f; // a hop, not a flight
    stats[1].breaks = 4;
    stats[2].falls = 2;
    stats[3].ghostDrops = 1;
    REQUIRE(computeAwards(stats, {4, 4, 4, 4}, 4).count == 0);
    stats[0].longestAir = 2.5f;
    const AwardState a = computeAwards(stats, {4, 4, 4, 4}, 4);
    REQUIRE(a.count == 1);
    REQUIRE(a.awards[0].type == AwardType::FrequentFlyer);
}

TEST_CASE("local multiplayer: people take the first seats, computers the rest", "[game][match][people]") {
    MatchOptions o;
    o.peopleCount = 3;
    MatchFlow m(createDefaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Brief));
    CHECK(m.peopleCount() == 3);
    for (u32 p = 0; p < 4; ++p) {
        CHECK((m.getPlayer(p).isHuman != 0) == (p < 3));
        CHECK(hasBrain(m, p) == (p >= 3));
    }
}

TEST_CASE("local multiplayer: the contest card and the bench pass from person to person",
          "[game][match][people]") {
    MatchOptions o;
    o.peopleCount = 2;
    MatchFlow m(createDefaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Brief));
    CHECK(m.screenSeat() == 0);
    m.pushCommand(MatchCommand{MatchCommandType::Choose, 1});
    m.pushCommand(MatchCommand{MatchCommandType::Ready});
    m.step(std::array<InputFrame, 4>{});
    CHECK(m.state().phase == MatchPhase::Brief); // 2P has not picked yet
    CHECK(m.screenSeat() == 1);
    m.pushCommand(MatchCommand{MatchCommandType::Ready});
    REQUIRE(runUntil(m, MatchPhase::Build, {}, 3));
    CHECK(m.screenSeat() == 0);
    // A bench click lands on the bench of whoever is at the screen.
    BuildBench& bench = *m.stage().bench;
    const u8 before1 = bench.world.get<BenchPlayer>(bench.getPlayerEntity(1))->trayPage;
    m.pushCommand(MatchCommand{MatchCommandType::Bench, 0, BenchCommand{BenchCommandType::ShowTray, 1}});
    m.step(std::array<InputFrame, 4>{});
    CHECK(bench.world.get<BenchPlayer>(bench.getPlayerEntity(0))->trayPage == 1);
    CHECK(bench.world.get<BenchPlayer>(bench.getPlayerEntity(1))->trayPage == before1);
    m.pushCommand(MatchCommand{MatchCommandType::Ready});
    m.step(std::array<InputFrame, 4>{});
    CHECK(m.state().phase == MatchPhase::Build); // 2P still building
    CHECK(m.screenSeat() == 1);
    m.pushCommand(MatchCommand{MatchCommandType::Bench, 0, BenchCommand{BenchCommandType::ShowTray, 1}});
    m.step(std::array<InputFrame, 4>{});
    CHECK(bench.world.get<BenchPlayer>(bench.getPlayerEntity(1))->trayPage == 1);
    m.pushCommand(MatchCommand{MatchCommandType::Ready});
    REQUIRE(runUntil(m, MatchPhase::Countdown, {}, 3));
}

TEST_CASE("local multiplayer: a gamepad joins on the first contest card only", "[game][match][people]") {
    MatchFlow m(createDefaultTuning(), MatchOptions{});
    REQUIRE(runUntil(m, MatchPhase::Brief));
    REQUIRE(m.peopleCount() == 1);
    m.pushCommand(MatchCommand{MatchCommandType::Join});
    m.step(std::array<InputFrame, 4>{});
    CHECK(m.peopleCount() == 2);
    CHECK(m.getPlayer(1).isHuman != 0);
    CHECK_FALSE(hasBrain(m, 1));
    for (int i = 0; i < 5; ++i) { // more than the seats: the last ones are ignored
        m.pushCommand(MatchCommand{MatchCommandType::Join});
        m.step(std::array<InputFrame, 4>{});
    }
    CHECK(m.peopleCount() == 4);
    // Everyone picks; from the second round on nobody can join.
    for (int i = 0; i < 4; ++i) {
        m.pushCommand(MatchCommand{MatchCommandType::Ready});
        m.step(std::array<InputFrame, 4>{});
    }
    REQUIRE(m.state().phase == MatchPhase::Build);
    MatchOptions two;
    two.peopleCount = 2;
    two.rounds = 2;
    MatchFlow later(createDefaultTuning(), two);
    Autopilot pilot = makeAutopilot(two.seed);
    const f32 dt = 1.0f / createDefaultTuning().physics.tickHz;
    for (u64 i = 0;
         i < u64{60} * 60 * 10 && !(later.state().phase == MatchPhase::Brief && later.state().round == 1);
         ++i) {
        later.step(thinkAutopilot(pilot, later, dt));
    }
    REQUIRE(later.state().round == 1);
    later.pushCommand(MatchCommand{MatchCommandType::Join});
    later.step(std::array<InputFrame, 4>{});
    CHECK(later.peopleCount() == 2);
}

TEST_CASE("local multiplayer: the autopilot plays a two-person match through", "[game][match][people]") {
    MatchOptions o;
    o.peopleCount = 2;
    o.rounds = 2;
    MatchFlow m(createDefaultTuning(), o);
    Autopilot pilot = makeAutopilot(o.seed);
    const f32 dt = 1.0f / createDefaultTuning().physics.tickHz;
    bool hasSecondBuilt = false;
    bool hasPlayed = false;
    for (u64 i = 0; i < u64{60} * 60 * 15 && pilot.isFinished == 0; ++i) {
        m.step(thinkAutopilot(pilot, m, dt));
        hasSecondBuilt = hasSecondBuilt || (m.state().phase == MatchPhase::Build && m.screenSeat() == 1);
        hasPlayed = hasPlayed || m.state().phase == MatchPhase::Play;
    }
    CHECK(pilot.isFinished != 0);
    CHECK(hasSecondBuilt);
    CHECK(hasPlayed);
}

TEST_CASE("local multiplayer: a moment counts more for any person in it", "[game][match][people]") {
    const GameEvent knock{GameEventType::Fall, 2, Vec2{}, 3};
    CHECK(computeMomentScore(knock, 1u << 0) < computeMomentScore(knock, (1u << 0) | (1u << 2)));
    CHECK(computeMomentScore(knock, 1u << 3) == computeMomentScore(knock, 1u << 2));
}

TEST_CASE("design note: knockouts, then a flight, hits, what carried you, pick-ups and parts lost",
          "[game][match][note]") {
    Contestant c{};
    PartTally t{};
    REQUIRE(createDesignNote(t, c).type == NoteType::None);
    t.breaks = kNoteMinBreaks;
    REQUIRE(createDesignNote(t, c).type == NoteType::Battered);
    c.isEliminated = 1; // lost parts and then lost: nothing to praise
    REQUIRE(createDesignNote(t, c).type == NoteType::None);
    t.picks = 2;
    REQUIRE(createDesignNote(t, c).type == NoteType::Picks);
    t.carried[kCoreSlot] = kNoteMinCarry - 1.0f;
    REQUIRE(createDesignNote(t, c).type == NoteType::Picks); // a short roll is not the story
    t.carried[kCoreSlot] = kNoteMinCarry + 5.0f;
    t.carried[static_cast<u32>(PartType::Thruster)] = kNoteMinCarry + 5.0f;
    t.carried[static_cast<u32>(PartType::Wheel)] = kNoteMinCarry + 20.0f;
    const DesignNote carried = createDesignNote(t, c);
    REQUIRE(carried.type == NoteType::Carried);                   // the race story beats pick-ups
    REQUIRE(carried.slot == static_cast<u8>(PartType::Thruster)); // what sets the design apart, not wheels
    REQUIRE(carried.metres == kNoteMinCarry + 5.0f);
    t.carried[static_cast<u32>(PartType::Thruster)] = kNoteMinCarry - 1.0f;
    REQUIRE(createDesignNote(t, c).slot == static_cast<u8>(PartType::Wheel)); // too little: the wheels then
    t.carried[static_cast<u32>(PartType::Wheel)] = kNoteMinCarry + 5.0f;
    REQUIRE(createDesignNote(t, c).slot ==
            static_cast<u8>(PartType::Wheel)); // wheels win a tie with the core
    t.carried[static_cast<u32>(PartType::Wheel)] = 0.0f;
    REQUIRE(createDesignNote(t, c).slot == kCoreSlot);
    t.hits[static_cast<u32>(PartType::Wheel)] = 100;
    t.hits[kCoreSlot] = 100;
    REQUIRE(createDesignNote(t, c).type == NoteType::Carried); // rolling into rivals is no strike
    t.hits[static_cast<u32>(PartType::Glove)] = kNoteMinHits - 1;
    REQUIRE(createDesignNote(t, c).type == NoteType::Carried); // a couple of hits is not the story
    t.hits[static_cast<u32>(PartType::Glove)] = kNoteMinHits;
    REQUIRE(createDesignNote(t, c).type == NoteType::Hits);
    c.longestAirSeconds = kNoteMinFlight;
    REQUIRE(createDesignNote(t, c).type == NoteType::Hits); // a long flight needs a flying part
    c.design.nodes[0] = PartNode{PartType::Balloon, kCoreParent, 0, 0, {}};
    c.design.count = 1;
    const DesignNote flight = createDesignNote(t, c);
    REQUIRE(flight.type == NoteType::Flight);
    REQUIRE(flight.slot == static_cast<u8>(PartType::Balloon));
    t.knockouts[static_cast<u32>(PartType::Paddle)] = 1;
    const DesignNote ko = createDesignNote(t, c);
    REQUIRE(ko.type == NoteType::Knockouts);
    REQUIRE(ko.slot == static_cast<u8>(PartType::Paddle));
    REQUIRE(ko.count == 1);
}

TEST_CASE("design note: a part wins a tie with the core, the core wins when ahead", "[game][match][note]") {
    const Contestant c{};
    PartTally t{};
    t.knockouts[kCoreSlot] = 2;
    t.knockouts[static_cast<u32>(PartType::Glove)] = 2;
    REQUIRE(createDesignNote(t, c).slot == static_cast<u8>(PartType::Glove));
    t.knockouts[kCoreSlot] = 3;
    REQUIRE(createDesignNote(t, c).slot == kCoreSlot);
    REQUIRE(getTallySlot(kBodyPart) == kCoreSlot);
    REQUIRE(getTallySlot(kTrapFall) == kPartSlots); // a ghost trap is no part of the design
    REQUIRE(getTallySlot(static_cast<u8>(PartType::Horn)) == static_cast<u32>(PartType::Horn));
}

TEST_CASE("match: results carry design notes that agree with the contest", "[game][match][note]") {
    std::array<u32, 7> types{};
    u32 rows = 0;
    u32 raceRows = 0;
    u32 raceNotes = 0;
    for (u64 seed = 1; seed <= 12; ++seed) {
        MatchOptions o;
        o.isBotsOnly = true;
        o.seed = seed;
        MatchFlow m(createDefaultTuning(), o);
        for (u32 round = 0; round < m.state().rounds; ++round) {
            REQUIRE(runUntil(m, MatchPhase::Results));
            const RoundResult& res = m.state().results[m.state().round];
            const bool isInRace = isRace(getContestClock(m.stage().arena->world).contest);
            for (u32 p = 0; p < m.playerCount(); ++p) {
                const DesignNote& note = res.notes[p];
                ++types[static_cast<u32>(note.type)];
                ++rows;
                raceRows += isInRace ? 1u : 0u;
                raceNotes += isInRace && note.type != NoteType::None ? 1u : 0u;
                if (note.type == NoteType::Carried) {
                    REQUIRE(isInRace); // only races credit the parts that carried you
                    REQUIRE(note.metres >= kNoteMinCarry);
                    REQUIRE(note.metres < 400.0f); // metres driven, not summed positions
                }
                const Contestant* c = findContestant(m.stage().arena->world, static_cast<u8>(p));
                REQUIRE(c != nullptr);
                if (note.type == NoteType::Knockouts) {
                    REQUIRE(note.count <= c->knockouts); // trap knockouts count there too
                }
                if (note.type == NoteType::Hits) {
                    REQUIRE(note.count < 60); // hits, not contact ticks
                }
                if (note.type == NoteType::Flight) {
                    REQUIRE(note.seconds == c->longestAirSeconds);
                }
            }
            if (round + 1u < m.state().rounds) {
                REQUIRE(runUntil(m, MatchPhase::Market));
            } else {
                REQUIRE(runUntil(m, MatchPhase::Final)); // through the awards, if anyone won one
            }
        }
    }
    std::printf(
        "design notes over %u rows: none %u, kos %u, hits %u, flight %u, carried %u, picks %u, battered %u; "
        "races %u of %u rows\n",
        rows, types[0], types[1], types[2], types[3], types[4], types[5], types[6], raceNotes, raceRows);
    REQUIRE(types[static_cast<u32>(NoteType::Knockouts)] > 0);
    REQUIRE(types[static_cast<u32>(NoteType::Hits)] > 0);
    REQUIRE(raceRows > 0);
    REQUIRE(raceNotes * 2u >= raceRows); // most racers now hear what carried them
}
