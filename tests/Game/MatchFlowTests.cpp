#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>
#include <variant>

#include "Arena/ContestArena.hpp"
#include "Arena/GameEvents.hpp"
#include "Blueprint/StarterBlueprint.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/Singleton.hpp"
#include "Match/Autopilot.hpp"
#include "Match/MatchFlow.hpp"
#include "Physics/PhysicsComponents.hpp"
#include "Rig/RigAssembly.hpp"
#include "Rig/RigComponents.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

// Steps with the given frames until the phase is reached (or the tick budget runs out).
bool RunUntil(MatchFlow& m, MatchPhase phase, std::array<InputFrame, 4> frames = {},
              u64 limit = u64{60} * 300) {
    for (u64 i = 0; i < limit && m.State().phase != phase; ++i) {
        m.Step(frames);
    }
    return m.State().phase == phase;
}

// A bots-only match at its first market, with the first picker handed to a person (bots
// wait a moment before they pick, so the turn is still open). Returns the picker.
u8 PutPersonFirst(MatchFlow& m) {
    REQUIRE(RunUntil(m, MatchPhase::Market));
    const MarketState& mk = ecs::GetSingleton<MarketState>(m.world);
    REQUIRE(mk.turnIndex == 0);
    const u8 picker = mk.order[0];
    m.GetPlayer(picker).isHuman = 1;
    return picker;
}

// Whether seat p is driven by a BotBrain.
bool HasBrain(MatchFlow& m, u32 p) {
    bool isFound = false;
    m.world.Query<MatchPlayer, BotBrain>().Each(
        [&](ecs::Entity, MatchPlayer& mp, BotBrain&) { isFound = isFound || mp.player == p; });
    return isFound;
}

} // namespace

TEST_CASE("match: a bots-only match plays every contest and scores every placing and title",
          "[game][match]") {
    const Tuning t = CreateDefaultTuning();
    const MatchSummary s = RunHeadlessMatch(t, 5);
    REQUIRE_FALSE(s.hasTimedOut);
    REQUIRE(s.rounds == DEFAULT_ROUNDS);
    // Ties share the better place, so a round hands out at least the points of four places.
    const u32 perRound = static_cast<u32>(t.placementPoints[0] + t.placementPoints[1] + t.placementPoints[2] +
                                          t.placementPoints[3]);
    REQUIRE(s.placed >= perRound * DEFAULT_ROUNDS);
    REQUIRE(static_cast<u32>(s.scores[0] + s.scores[1] + s.scores[2] + s.scores[3]) ==
            s.placed + s.awards * static_cast<u32>(t.awardPoints));
    REQUIRE(s.awards > 0);
    // Three different contests drawn from all of them.
    std::array<int, CONTEST_COUNT> seen{};
    for (u32 r = 0; r < s.rounds; ++r) {
        ++seen[static_cast<u32>(s.order[r])];
    }
    for (const int n : seen) {
        REQUIRE(n <= 1);
    }
}

TEST_CASE("match: the same seed plays the same match", "[game][match][determinism]") {
    const Tuning t = CreateDefaultTuning();
    const MatchSummary a = RunHeadlessMatch(t, 9);
    const MatchSummary b = RunHeadlessMatch(t, 9);
    REQUIRE(a.scores == b.scores);
    REQUIRE(a.hash == b.hash);
    REQUIRE(a.ticks == b.ticks);
    const MatchSummary c = RunHeadlessMatch(t, 10);
    REQUIRE(c.hash != a.hash);
}

TEST_CASE("match: the person plays seat 1 and computers take the other seats", "[game][match]") {
    MatchFlow m(CreateDefaultTuning(), MatchOptions{});
    REQUIRE(m.State().phase == MatchPhase::Brief); // no lobby to join: straight to the contest card
    REQUIRE(m.GetPlayer(HUMAN_SEAT).isHuman == 1);
    u32 bots = 0;
    m.world.Query<MatchPlayer, BotBrain>().Each([&](ecs::Entity, const MatchPlayer& mp, const BotBrain&) {
        REQUIRE(mp.player != HUMAN_SEAT);
        REQUIRE(mp.isHuman == 0);
        ++bots;
    });
    REQUIRE(bots == 3);
}

TEST_CASE("match: bench clicks reach the person's bench and ready ends the build", "[game][match]") {
    MatchFlow m(CreateDefaultTuning(), MatchOptions{});
    m.PushRequest(MatchRequest{MatchRequestType::Ready}); // start from the first template
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Build);
    BuildBench& bench = *m.Stage().bench;
    const BenchPlayer& bp = *bench.world.Get<BenchPlayer>(bench.GetPlayerEntity(HUMAN_SEAT));
    m.PushRequest(MatchRequest{MatchRequestType::Bench, 0, BenchCommand{BenchCommandType::SelectSocket, 1}});
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(bp.hasSelection == 1);
    REQUIRE(bp.cursor == 1);
    // Driving the test rig is only driving: a stray key never ends the build.
    InputFrame keys{};
    keys.moveY = 127;
    keys.buttons = static_cast<u8>(GetActionButton(0) | ButtonJump);
    m.Step(std::array<InputFrame, 4>{keys});
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Build);
    m.PushRequest(MatchRequest{MatchRequestType::Ready});
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Countdown);
    REQUIRE(m.Stage().bench == nullptr);
    REQUIRE(m.Stage().arena != nullptr);
}

TEST_CASE("brief: round one offers three affordable templates for the contest", "[game][match]") {
    const Tuning t = CreateDefaultTuning();
    MatchFlow m(t, MatchOptions{});
    const BriefOptions o = CreateBriefOptions(m.world, HUMAN_SEAT);
    REQUIRE(o.count == 3);
    constexpr std::array<std::array<const char*, 3>, CONTEST_COUNT> EXPECTED{{
        {"speedster", "rocket", "pogo"},
        {"bruiser", "blender", "prankster"},
        {"rocket", "grabber", "speedster"},
        {"bruiser", "crawler", "blender"},
        {"magneto", "crawler", "rocket"},
    }};
    const auto& names = EXPECTED[static_cast<u32>(m.State().order[0])];
    for (u32 i = 0; i < o.count; ++i) {
        REQUIRE_FALSE(o.items[i].isLastRoundRig);
        REQUIRE(std::string(o.items[i].name) == names[i]);
        REQUIRE(o.items[i].design.count > 0);
        REQUIRE(ComputeTotalCost(o.items[i].design, t) <= t.budget.initial);
    }
}

TEST_CASE("brief: later rounds offer keep plus two templates", "[game][match]") {
    MatchFlow m(CreateDefaultTuning(), MatchOptions{});
    m.State().round = 1;
    m.GetPlayer(HUMAN_SEAT).design = CreateStarterBlueprint(1);
    const BriefOptions o = CreateBriefOptions(m.world, HUMAN_SEAT);
    REQUIRE(o.count == 3);
    REQUIRE(o.items[0].isLastRoundRig);
    REQUIRE(o.items[0].design.count == CreateStarterBlueprint(1).count);
    REQUIRE_FALSE(o.items[1].isLastRoundRig);
    REQUIRE_FALSE(o.items[2].isLastRoundRig);
}

TEST_CASE("brief offers only affordable designs", "[game][match]") {
    const Tuning t = CreateDefaultTuning();
    MatchFlow m(t, MatchOptions{});
    m.GetPlayer(HUMAN_SEAT).budget = 5.0f;
    const BriefOptions o = CreateBriefOptions(m.world, HUMAN_SEAT);
    REQUIRE(o.count == 3); // other templates fill the places of those too dear
    for (u32 i = 0; i < o.count; ++i) {
        REQUIRE(ComputeTotalCost(o.items[i].design, t) <= 5.0f);
    }
    m.GetPlayer(HUMAN_SEAT).budget = 0.0f;
    REQUIRE(CreateBriefOptions(m.world, HUMAN_SEAT).count == 0);
    m.PushRequest(MatchRequest{MatchRequestType::Ready}); // still lets the person build
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Build);
}

TEST_CASE("brief: choose then ready sets the design and opens the build", "[game][match]") {
    MatchFlow m(CreateDefaultTuning(), MatchOptions{});
    const BriefOptions o = CreateBriefOptions(m.world, HUMAN_SEAT);
    m.PushRequest(MatchRequest{MatchRequestType::Choose, 2});
    m.PushRequest(MatchRequest{MatchRequestType::Choose, 7}); // no such option: ignored
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.GetPlayer(HUMAN_SEAT).choiceIndex == 2);
    REQUIRE(m.State().phase == MatchPhase::Brief);
    m.PushRequest(MatchRequest{MatchRequestType::Ready});
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Build);
    REQUIRE(m.GetPlayer(HUMAN_SEAT).design.count == o.items[2].design.count);
    BuildBench& bench = *m.Stage().bench;
    REQUIRE(bench.world.Get<BenchPlayer>(bench.GetPlayerEntity(HUMAN_SEAT))->design.count ==
            o.items[2].design.count);
}

TEST_CASE("enter on the brief confirms once", "[game][match]") {
    MatchFlow m(CreateDefaultTuning(), MatchOptions{});
    m.PushRequest(MatchRequest{MatchRequestType::Ready});
    m.PushRequest(MatchRequest{MatchRequestType::Ready}); // a second press in the same tick
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Build);
    REQUIRE(m.GetPlayer(HUMAN_SEAT).isReady == 0); // the build still waits for its own ready
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Build);
}

TEST_CASE("brief: a bots-only match passes through in one tick", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    MatchFlow m(CreateDefaultTuning(), o);
    REQUIRE(m.State().phase == MatchPhase::Build); // the brief went by at once
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Countdown); // every bot is ready
}

TEST_CASE("build: with a person the build waits for ready however long it takes", "[game][match]") {
    MatchFlow m(CreateDefaultTuning(), MatchOptions{});
    m.PushRequest(MatchRequest{MatchRequestType::Ready});
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Build);
    for (u32 i = 0; i < 60u * 90u; ++i) { // longer than the old 60 s limit
        m.Step(std::array<InputFrame, 4>{});
    }
    REQUIRE(m.State().phase == MatchPhase::Build);
    m.PushRequest(MatchRequest{MatchRequestType::Ready});
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Countdown);
}

TEST_CASE("match: a request lasts one tick, whatever the phase", "[game][match]") {
    MatchFlow m(CreateDefaultTuning(), MatchOptions{});
    m.PushRequest(MatchRequest{MatchRequestType::Continue}); // means nothing on the contest card
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.world.Query<MatchRequest>().Count() == 0);
    for (u32 i = 0; i < 20; ++i) {
        m.PushRequest(MatchRequest{MatchRequestType::Pass});
    }
    REQUIRE(m.world.Query<MatchRequest>().Count() == MAX_MATCH_REQUESTS);
}

TEST_CASE("match: the budget grows every round and broken parts stay broken", "[game][match]") {
    Tuning t = CreateDefaultTuning();
    t.autoPickupDelay = 1e6f; // the bot must not take its part back before the round ends
    MatchOptions o;
    o.isBotsOnly = true;
    MatchFlow m(t, o);
    REQUIRE(RunUntil(m, MatchPhase::Play));
    REQUIRE(m.GetPlayer(0).budget == t.budget.initial);
    // Knock a part off seat 2's rig, then let the round finish.
    Arena& arena = *m.Stage().arena;
    ecs::Entity part{};
    arena.world.Query<RigPart>(ecs::Without<Debris>{}).Each([&](ecs::Entity e, const RigPart& p) {
        const Rig* rig = arena.world.Get<Rig>(p.owner);
        if (rig != nullptr && rig->player == 2 && p.node == 0) {
            part = e;
        }
    });
    REQUIRE_FALSE(part.IsNull());
    const u8 before = arena.world.Get<RigDesign>(arena.world.Get<RigPart>(part)->owner)->blueprint.count;
    DetachPart(arena.world, part);
    REQUIRE(RunUntil(m, MatchPhase::Results));
    REQUIRE(m.GetPlayer(2).design.count < before);
    REQUIRE(RunUntil(m, MatchPhase::Build));
    REQUIRE(m.GetPlayer(0).budget == t.budget.initial + t.budget.perRound);
}

TEST_CASE("match: the autopilot plays the person's match through", "[game][match]") {
    MatchOptions o;
    o.rounds = 2;
    MatchFlow m(CreateDefaultTuning(), o);
    Autopilot pilot = MakeAutopilot(o.seed);
    const f32 dt = 1.0f / CreateDefaultTuning().physics.tickHz;
    std::array<InputFrame, 4> frames{};
    bool hasPlayed = false;
    bool hasShopped = false;
    u8 tray = 0;
    for (u64 i = 0; i < u64{60} * 60 * 10 && pilot.isFinished == 0; ++i) {
        frames = ThinkAutopilot(pilot, m, dt);
        m.Step(frames);
        hasPlayed = hasPlayed || m.State().phase == MatchPhase::Play;
        hasShopped = hasShopped || m.State().phase == MatchPhase::Market;
        if (m.Stage().bench != nullptr) {
            BuildBench& bench = *m.Stage().bench;
            tray = std::max(tray, bench.world.Get<BenchPlayer>(bench.GetPlayerEntity(HUMAN_SEAT))->trayPage);
        }
    }
    REQUIRE(pilot.isFinished != 0); // it left the final standings by itself
    REQUIRE(hasPlayed);
    REQUIRE(hasShopped);
    REQUIRE(tray == 1); // the first bench showed the second tray tab
}

TEST_CASE("match: the first round never has a mutator, later ones may", "[game][match]") {
    Tuning t = CreateDefaultTuning();
    t.mutators.chance = 1.0f;
    MatchOptions o;
    o.isBotsOnly = true;
    o.rounds = 2;
    MatchFlow m(t, o);
    REQUIRE(RunUntil(m, MatchPhase::Countdown));
    REQUIRE(GetContestClock(m.Stage().arena->world).mutator == Mutator::None);
    REQUIRE(RunUntil(m, MatchPhase::Market));
    REQUIRE(RunUntil(m, MatchPhase::Countdown));
    REQUIRE(m.State().round == 1);
    REQUIRE(GetContestClock(m.Stage().arena->world).mutator != Mutator::None);
}

TEST_CASE("match: the first finisher cuts the clock to the finish rush", "[game][match]") {
    const Tuning t = CreateDefaultTuning();
    MatchOptions o;
    o.isBotsOnly = true;
    MatchFlow m(t, o);
    REQUIRE(RunUntil(m, MatchPhase::Play));
    REQUIRE(m.State().timer > t.durations.finishRush + 1.0f);
    ContestClock& clock = GetContestClock(m.Stage().arena->world);
    clock.firstFinishTime = clock.time; // someone crosses the line now
    m.Step({});
    REQUIRE(m.State().timer <= t.durations.finishRush);
}

TEST_CASE("match: bots never press for a person's seat", "[game][match]") {
    MatchFlow m(CreateDefaultTuning(), MatchOptions{});
    m.PushRequest(MatchRequest{MatchRequestType::Ready}); // start from the first template
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Build);
    m.PushRequest(MatchRequest{MatchRequestType::Ready}); // and race it as it is
    REQUIRE(RunUntil(m, MatchPhase::Play));
    InputFrame right{};
    right.moveX = 127;
    bool hasBotPressed = false;
    Arena& arena = *m.Stage().arena;
    const f32 x0 = arena.world.Get<physics::Pose>(FindContestant(arena.world, 0)->rig)->position.x;
    for (int i = 0; i < 120 && m.State().phase == MatchPhase::Play; ++i) {
        m.Step(std::array<InputFrame, 4>{right});
        const MatchFrames& f = ecs::GetSingleton<MatchFrames>(m.world);
        REQUIRE(f.frames[0].moveX == 0); // the person's seat has no bot frame
        REQUIRE(f.frames[0].buttons == 0);
        hasBotPressed = hasBotPressed || f.frames[1].moveX != 0 || f.frames[2].moveX != 0;
    }
    REQUIRE(hasBotPressed);
    const Contestant* c = FindContestant(arena.world, 0);
    if (arena.world.IsAlive(c->rig)) {
        REQUIRE(arena.world.Get<physics::Pose>(c->rig)->position.x != x0);
    }
}

TEST_CASE("match: the final standings order seats by score", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    MatchFlow m(CreateDefaultTuning(), o);
    REQUIRE(RunUntil(m, MatchPhase::Final, {}, 60ull * 60ull * 20ull));
    const Ranking r = m.ComputeStandings();
    REQUIRE(r.count == m.PlayerCount());
    for (u32 i = 0; i + 1 < r.count; ++i) {
        REQUIRE(m.GetPlayer(r.order[i]).score >= m.GetPlayer(r.order[i + 1]).score);
        REQUIRE(r.place[i] <= r.place[i + 1]);
    }
}

TEST_CASE("match: goals and knockouts reach the announcement feed", "[game][match]") {
    // The first seed whose match opens with the heist.
    MatchOptions o;
    o.isBotsOnly = true;
    std::unique_ptr<MatchFlow> flow;
    for (o.seed = 1; o.seed < 40; ++o.seed) {
        flow = std::make_unique<MatchFlow>(CreateDefaultTuning(), o);
        REQUIRE(RunUntil(*flow, MatchPhase::Play));
        if (GetContestClock(flow->Stage().arena->world).contest == ContestType::Heist) {
            break;
        }
    }
    MatchFlow& m = *flow;
    REQUIRE(GetContestClock(m.Stage().arena->world).contest == ContestType::Heist);
    HeistState& h = ecs::GetSingleton<HeistState>(m.Stage().arena->world);
    h.lastTouchPlayer = 3;
    b2Body_SetTransform(m.Stage().arena->world.Get<physics::RigidBody>(h.ball)->id, b2Vec2{18.0f, 1.5f},
                        b2Rot_identity);
    const u32 before = ecs::GetSingleton<MatchFeed>(m.world).serial;
    m.Step({});
    const MatchFeed& feed = ecs::GetSingleton<MatchFeed>(m.world);
    REQUIRE(feed.serial == before + 1);
    const Announcement& a = feed.items[feed.serial % feed.items.size()];
    REQUIRE(std::holds_alternative<GoalEvent>(a.event));
    REQUIRE(GetEventPlayer(a.event) == 3);
}

TEST_CASE("match: a one-round match goes straight to the final standings", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.rounds = 1;
    MatchFlow m(CreateDefaultTuning(), o);
    REQUIRE(RunUntil(m, MatchPhase::Final, {}, 60ull * 60ull * 5ull));
    REQUIRE(m.State().round == 1);
}

TEST_CASE("match: results come straight after the contest and scores are the placing points",
          "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.rounds = 1;
    o.seed = 4;
    MatchFlow m(CreateDefaultTuning(), o);
    REQUIRE(RunUntil(m, MatchPhase::Outro, {}, 60ull * 60ull * 5ull));
    REQUIRE(RunUntil(m, MatchPhase::Results, {}, 60ull * 10ull));
    const RoundResult& r = m.State().results[0];
    for (u32 p = 0; p < m.PlayerCount(); ++p) {
        REQUIRE(m.GetPlayer(p).score == r.gains[p]);
    }
}

TEST_CASE("market: the person buys an offer with a click or lets the turn go", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.seed = 3;
    MatchFlow m(CreateDefaultTuning(), o);
    const u8 picker = PutPersonFirst(m);
    const MarketState& mk = ecs::GetSingleton<MarketState>(m.world);
    m.PushRequest(MatchRequest{MatchRequestType::Buy, 2});
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(mk.takenBy[2] == picker);
    REQUIRE(m.GetPlayer(picker).coupon == mk.offers[2]);
    REQUIRE(mk.turnIndex == 1);
}

TEST_CASE("market: a pass gives the turn away without a coupon", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.seed = 3;
    MatchFlow m(CreateDefaultTuning(), o);
    const u8 picker = PutPersonFirst(m);
    const MarketState& mk = ecs::GetSingleton<MarketState>(m.world);
    m.PushRequest(MatchRequest{MatchRequestType::Buy, static_cast<u8>(MARKET_OFFERS)}); // no such offer
    m.PushRequest(MatchRequest{MatchRequestType::Pass});
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(mk.turnIndex == 1);
    REQUIRE(m.GetPlayer(picker).coupon == PartType::Count);
    REQUIRE(mk.takenBy == std::array<u8, MARKET_OFFERS>{NO_PLAYER, NO_PLAYER, NO_PLAYER, NO_PLAYER});
}

TEST_CASE("match: play again from the final standings starts a new build", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.rounds = 1;
    MatchFlow m(CreateDefaultTuning(), o);
    REQUIRE(RunUntil(m, MatchPhase::Final, {}, 60ull * 60ull * 5ull));
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Final); // waits for the person
    m.GetPlayer(HUMAN_SEAT).isHuman = 1;
    m.PushRequest(MatchRequest{MatchRequestType::Continue});
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Build);
    REQUIRE(m.State().round == 0);
}

TEST_CASE("market: the lowest score picks first, ties from a rotating seat", "[game][match][fairness]") {
    REQUIRE(ComputeMarketOrder({9, 3, 5, 3}, 4, 0) == std::array<u8, MAX_CONTESTANTS>{1, 3, 2, 0});
    REQUIRE(ComputeMarketOrder({2, 1, 0, 0}, 2, 0) == std::array<u8, MAX_CONTESTANTS>{1, 0, 2, 3});
    // The tie between seats 1 and 3 starts from seat 2 in round 2: seat 3 goes first.
    REQUIRE(ComputeMarketOrder({9, 3, 5, 3}, 4, 2) == std::array<u8, MAX_CONTESTANTS>{3, 1, 2, 0});
    REQUIRE(ComputeMarketOrder({0, 0, 0, 0}, 4, 1) == std::array<u8, MAX_CONTESTANTS>{1, 2, 3, 0});
}

TEST_CASE("final: ties break on contest points, then share the place", "[game][match][fairness]") {
    // Seats 0 and 2 have 6 each, but seat 2 won its 6 in contests and seat 0 leaned on awards.
    Ranking r = ComputeFinalRanking({6, 5, 6, 2}, {3, 5, 6, 2}, 4);
    REQUIRE(r.count == 4);
    REQUIRE(r.order == std::array<u8, MAX_CONTESTANTS>{2, 0, 1, 3});
    REQUIRE(r.place == std::array<u8, MAX_CONTESTANTS>{0, 1, 2, 3});
    // A full tie shares first place; the seat number never decides it.
    r = ComputeFinalRanking({6, 6, 6, 6}, {5, 5, 5, 5}, 4);
    REQUIRE(r.place == std::array<u8, MAX_CONTESTANTS>{0, 0, 0, 0});
    r = ComputeFinalRanking({4, 7, 7, 1}, {4, 6, 6, 1}, 4);
    REQUIRE(r.order == std::array<u8, MAX_CONTESTANTS>{1, 2, 0, 3});
    REQUIRE(r.place == std::array<u8, MAX_CONTESTANTS>{0, 0, 2, 3});
    r = ComputeFinalRanking({1, 3, 0, 0}, {1, 3, 0, 0}, 2);
    REQUIRE(r.count == 2);
    REQUIRE(r.order[0] == 1);
    // Level on score and contest points: more contest wins first, then the better last contest.
    r = ComputeFinalRanking({6, 6, 2, 1}, {5, 5, 2, 1}, 4, {0, 1, 0, 0}, {1, 2, 0, 3});
    REQUIRE(r.order[0] == 1);
    REQUIRE(r.place[1] == 1);
    r = ComputeFinalRanking({6, 6, 2, 1}, {5, 5, 2, 1}, 4, {1, 1, 0, 0}, {2, 1, 0, 3});
    REQUIRE(r.order[0] == 1);
    REQUIRE(r.place[1] == 1);
}

TEST_CASE("market: a coupon takes the discount off the first bought part of its type", "[game][match]") {
    const Tuning t = CreateDefaultTuning();
    Blueprint bp;
    i32 n = NO_NODE;
    REQUIRE(AddPart(bp, CORE_PARENT, 0, PartType::Glove, &n) == EditResult::Ok);
    REQUIRE(AddPart(bp, CORE_PARENT, 4, PartType::Glove, &n) == EditResult::Ok);
    const f32 glove = t.parts[static_cast<u32>(PartType::Glove)].cost;
    REQUIRE(CountPaidParts(bp, PartType::Glove) == 2);
    REQUIRE(ComputeCouponDiscount(bp, t, Coupon{PartType::Glove, 0}) == glove * t.market.discount);
    REQUIRE(ComputeCouponDiscount(bp, t, Coupon{PartType::Glove, 1}) == glove * t.market.discount);
    REQUIRE(ComputeCouponDiscount(bp, t, Coupon{PartType::Glove, 2}) == 0.0f); // nothing new bought
    REQUIRE(ComputeCouponDiscount(bp, t, Coupon{PartType::Wheel, 0}) == 0.0f);
    REQUIRE(ComputeCouponDiscount(bp, t, Coupon{}) == 0.0f);
    MarkPartsFree(bp); // picked-up parts were never bought
    REQUIRE(ComputeCouponDiscount(bp, t, Coupon{PartType::Glove, 0}) == 0.0f);
}

TEST_CASE("awards: ties go to the lower total, zero values win nothing", "[game][match]") {
    std::array<AwardStats, MAX_CONTESTANTS> stats{};
    stats[0].breaks = 6;
    stats[2].breaks = 6;    // same as P1, but P3 has fewer points
    stats[1].knockouts = 5; // best supporting needs no contest wins...
    stats[1].wins = 1;      // ...so P2 is out
    stats[3].knockouts = 2;
    stats[0].longestAir = 3.0f;
    stats[3].falls = 3;
    const AwardState a = ComputeAwards(stats, {10, 3, 6, 1}, 4);
    // Nobody dropped anything as a ghost, and the only daredevil (P4) already has a title.
    REQUIRE(a.count == 3);
    REQUIRE(a.awards[0].type == AwardType::MostBroken);
    REQUIRE(a.awards[0].player == 2);
    REQUIRE(a.awards[1].type == AwardType::FrequentFlyer);
    REQUIRE(a.awards[1].player == 0);
    REQUIRE(a.awards[2].type == AwardType::BestSupporting);
    REQUIRE(a.awards[2].player == 3);
    REQUIRE(ComputeAwards({}, {}, 4).count == 0);
}

TEST_CASE("market: bots buy between contests and spend the discount", "[game][match]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.seed = 3;
    MatchFlow m(CreateDefaultTuning(), o);
    REQUIRE(RunUntil(m, MatchPhase::Market));
    const MarketState& mk = ecs::GetSingleton<MarketState>(m.world);
    std::array<u16, MAX_CONTESTANTS> scores{};
    for (u32 p = 0; p < 4; ++p) {
        scores[p] = m.GetPlayer(p).score;
    }
    REQUIRE(mk.order == ComputeMarketOrder(scores, 4, m.State().round));
    REQUIRE(RunUntil(m, MatchPhase::Build));
    u32 coupons = 0;
    for (u32 p = 0; p < 4; ++p) {
        coupons += m.GetPlayer(p).coupon != PartType::Count ? 1u : 0u;
    }
    REQUIRE(coupons == MARKET_OFFERS); // one offer per seat: the leader picks too
    REQUIRE(m.GetPlayer(mk.order[3]).coupon != PartType::Count);
}

TEST_CASE("awards: a contest winner is never the best supporting player", "[game][match]") {
    for (u64 seed : {1ull, 3ull}) {
        MatchOptions o;
        o.isBotsOnly = true;
        o.seed = seed;
        o.rounds = 1;
        MatchFlow m(CreateDefaultTuning(), o);
        REQUIRE(RunUntil(m, MatchPhase::Final, {}, u64{60} * 200));
        const u8 winner = m.State().results[0].ranking.order[0];
        const AwardState& a = ecs::GetSingleton<AwardState>(m.world);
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
    MatchFlow m(CreateDefaultTuning(), o);
    REQUIRE(RunUntil(m, MatchPhase::Awards));
    m.GetPlayer(HUMAN_SEAT).isHuman = 1;
    const AwardState& a = ecs::GetSingleton<AwardState>(m.world);
    REQUIRE(a.count > 0);
    m.PushRequest(MatchRequest{MatchRequestType::Continue});
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Awards);
    REQUIRE(a.time >= static_cast<f32>(a.count) * AWARD_REVEAL_SECONDS);
    m.PushRequest(MatchRequest{MatchRequestType::Continue});
    m.Step(std::array<InputFrame, 4>{});
    m.Step(std::array<InputFrame, 4>{});
    REQUIRE(m.State().phase == MatchPhase::Final);
}

TEST_CASE("awards: nobody takes more than one title", "[game][match]") {
    std::array<AwardStats, MAX_CONTESTANTS> stats{};
    AwardStats& top = stats[1]; // tops every list
    top.breaks = 9;
    top.falls = 9;
    top.ghostDrops = 9;
    top.knockouts = 9;
    top.longestAir = 9.0f;
    stats[0].falls = 3;
    stats[2].knockouts = 2;
    stats[3].longestAir = 2.5f;
    const AwardState a = ComputeAwards(stats, {4, 4, 4, 4}, 4);
    std::array<u32, MAX_CONTESTANTS> titles{};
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
    std::array<AwardStats, MAX_CONTESTANTS> stats{};
    stats[0].breaks = 8;
    stats[0].longestAir = 3.0f; // the only flyer
    stats[1].breaks = 5;
    const AwardState a = ComputeAwards(stats, {4, 4, 4, 4}, 4);
    REQUIRE(a.count == 2);
    REQUIRE(a.awards[0].type == AwardType::MostBroken); // still shown in the listed order
    REQUIRE(a.awards[0].player == 1);
    REQUIRE(a.awards[1].type == AwardType::FrequentFlyer);
    REQUIRE(a.awards[1].player == 0);
}

TEST_CASE("match: a match still running at the tick limit says it timed out", "[game][match]") {
    Tuning t = CreateDefaultTuning();
    t.physics.tickHz = 10.0f;         // keeps the 30 minutes cheap to simulate
    t.durations.event = 3600.0f;      // the crown heist plays its full hour:
    t.levels.heist.goalsToWin = 0.0f; // no goal count ends it
    u64 seed = 1;                     // the first seed whose match opens with the heist
    while (MatchFlow(t, MatchOptions{.seed = seed}).State().order[0] != ContestType::Heist) {
        ++seed;
    }
    const MatchSummary s = RunHeadlessMatch(t, seed);
    REQUIRE(s.hasTimedOut);
    REQUIRE(s.ticks == static_cast<u64>(30.0 * 60.0 * 10.0));
}

TEST_CASE("awards: a value under the kind's minimum wins nothing", "[game][match]") {
    std::array<AwardStats, MAX_CONTESTANTS> stats{};
    stats[0].longestAir = 2.3f; // a hop, not a flight
    stats[1].breaks = 4;
    stats[2].falls = 2;
    stats[3].ghostDrops = 1;
    REQUIRE(ComputeAwards(stats, {4, 4, 4, 4}, 4).count == 0);
    stats[0].longestAir = 2.5f;
    const AwardState a = ComputeAwards(stats, {4, 4, 4, 4}, 4);
    REQUIRE(a.count == 1);
    REQUIRE(a.awards[0].type == AwardType::FrequentFlyer);
}

TEST_CASE("local multiplayer: people take the first seats, computers the rest", "[game][match][people]") {
    MatchOptions o;
    o.peopleCount = 3;
    MatchFlow m(CreateDefaultTuning(), o);
    REQUIRE(RunUntil(m, MatchPhase::Brief));
    CHECK(m.PeopleCount() == 3);
    for (u32 p = 0; p < 4; ++p) {
        CHECK((m.GetPlayer(p).isHuman != 0) == (p < 3));
        CHECK(HasBrain(m, p) == (p >= 3));
    }
}

TEST_CASE("local multiplayer: the contest card and the bench pass from person to person",
          "[game][match][people]") {
    MatchOptions o;
    o.peopleCount = 2;
    MatchFlow m(CreateDefaultTuning(), o);
    REQUIRE(RunUntil(m, MatchPhase::Brief));
    CHECK(m.ScreenSeat() == 0);
    m.PushRequest(MatchRequest{MatchRequestType::Choose, 1});
    m.PushRequest(MatchRequest{MatchRequestType::Ready});
    m.Step(std::array<InputFrame, 4>{});
    CHECK(m.State().phase == MatchPhase::Brief); // 2P has not picked yet
    CHECK(m.ScreenSeat() == 1);
    m.PushRequest(MatchRequest{MatchRequestType::Ready});
    REQUIRE(RunUntil(m, MatchPhase::Build, {}, 3));
    CHECK(m.ScreenSeat() == 0);
    // A bench click lands on the bench of whoever is at the screen.
    BuildBench& bench = *m.Stage().bench;
    const u8 before1 = bench.world.Get<BenchPlayer>(bench.GetPlayerEntity(1))->trayPage;
    m.PushRequest(MatchRequest{MatchRequestType::Bench, 0, BenchCommand{BenchCommandType::ShowTray, 1}});
    m.Step(std::array<InputFrame, 4>{});
    CHECK(bench.world.Get<BenchPlayer>(bench.GetPlayerEntity(0))->trayPage == 1);
    CHECK(bench.world.Get<BenchPlayer>(bench.GetPlayerEntity(1))->trayPage == before1);
    m.PushRequest(MatchRequest{MatchRequestType::Ready});
    m.Step(std::array<InputFrame, 4>{});
    CHECK(m.State().phase == MatchPhase::Build); // 2P still building
    CHECK(m.ScreenSeat() == 1);
    m.PushRequest(MatchRequest{MatchRequestType::Bench, 0, BenchCommand{BenchCommandType::ShowTray, 1}});
    m.Step(std::array<InputFrame, 4>{});
    CHECK(bench.world.Get<BenchPlayer>(bench.GetPlayerEntity(1))->trayPage == 1);
    m.PushRequest(MatchRequest{MatchRequestType::Ready});
    REQUIRE(RunUntil(m, MatchPhase::Countdown, {}, 3));
}

TEST_CASE("local multiplayer: a gamepad joins on the first contest card only", "[game][match][people]") {
    MatchFlow m(CreateDefaultTuning(), MatchOptions{});
    REQUIRE(RunUntil(m, MatchPhase::Brief));
    REQUIRE(m.PeopleCount() == 1);
    m.PushRequest(MatchRequest{MatchRequestType::Join});
    m.Step(std::array<InputFrame, 4>{});
    CHECK(m.PeopleCount() == 2);
    CHECK(m.GetPlayer(1).isHuman != 0);
    CHECK_FALSE(HasBrain(m, 1));
    for (int i = 0; i < 5; ++i) { // more than the seats: the last ones are ignored
        m.PushRequest(MatchRequest{MatchRequestType::Join});
        m.Step(std::array<InputFrame, 4>{});
    }
    CHECK(m.PeopleCount() == 4);
    // Everyone picks; from the second round on nobody can join.
    for (int i = 0; i < 4; ++i) {
        m.PushRequest(MatchRequest{MatchRequestType::Ready});
        m.Step(std::array<InputFrame, 4>{});
    }
    REQUIRE(m.State().phase == MatchPhase::Build);
    MatchOptions two;
    two.peopleCount = 2;
    two.rounds = 2;
    MatchFlow later(CreateDefaultTuning(), two);
    Autopilot pilot = MakeAutopilot(two.seed);
    const f32 dt = 1.0f / CreateDefaultTuning().physics.tickHz;
    for (u64 i = 0;
         i < u64{60} * 60 * 10 && !(later.State().phase == MatchPhase::Brief && later.State().round == 1);
         ++i) {
        later.Step(ThinkAutopilot(pilot, later, dt));
    }
    REQUIRE(later.State().round == 1);
    later.PushRequest(MatchRequest{MatchRequestType::Join});
    later.Step(std::array<InputFrame, 4>{});
    CHECK(later.PeopleCount() == 2);
}

TEST_CASE("local multiplayer: the autopilot plays a two-person match through", "[game][match][people]") {
    MatchOptions o;
    o.peopleCount = 2;
    o.rounds = 2;
    MatchFlow m(CreateDefaultTuning(), o);
    Autopilot pilot = MakeAutopilot(o.seed);
    const f32 dt = 1.0f / CreateDefaultTuning().physics.tickHz;
    bool hasSecondBuilt = false;
    bool hasPlayed = false;
    for (u64 i = 0; i < u64{60} * 60 * 15 && pilot.isFinished == 0; ++i) {
        m.Step(ThinkAutopilot(pilot, m, dt));
        hasSecondBuilt = hasSecondBuilt || (m.State().phase == MatchPhase::Build && m.ScreenSeat() == 1);
        hasPlayed = hasPlayed || m.State().phase == MatchPhase::Play;
    }
    CHECK(pilot.isFinished != 0);
    CHECK(hasSecondBuilt);
    CHECK(hasPlayed);
}

TEST_CASE("local multiplayer: a moment counts more for any person in it", "[game][match][people]") {
    const HighlightEvent knock = FallEvent{2, Vec2{}, Knockout{3, HitWeapon{}}};
    CHECK(ComputeMomentScore(knock, 1u << 0) < ComputeMomentScore(knock, (1u << 0) | (1u << 2)));
    CHECK(ComputeMomentScore(knock, 1u << 3) == ComputeMomentScore(knock, 1u << 2));
}

TEST_CASE("design note: knockouts, then a flight, hits, what carried you, pick-ups and parts lost",
          "[game][match][note]") {
    Contestant c{};
    PartTally t{};
    REQUIRE(CreateDesignNote(t, c).type == NoteType::None);
    t.breaks = NOTE_MIN_BREAKS;
    REQUIRE(CreateDesignNote(t, c).type == NoteType::Battered);
    c.isEliminated = 1; // lost parts and then lost: nothing to praise
    REQUIRE(CreateDesignNote(t, c).type == NoteType::None);
    t.picks = 2;
    REQUIRE(CreateDesignNote(t, c).type == NoteType::Picks);
    t.carried[CORE_SLOT] = NOTE_MIN_CARRY - 1.0f;
    REQUIRE(CreateDesignNote(t, c).type == NoteType::Picks); // a short roll is not the story
    t.carried[CORE_SLOT] = NOTE_MIN_CARRY + 5.0f;
    t.carried[static_cast<u32>(PartType::Thruster)] = NOTE_MIN_CARRY + 5.0f;
    t.carried[static_cast<u32>(PartType::Wheel)] = NOTE_MIN_CARRY + 20.0f;
    const DesignNote carried = CreateDesignNote(t, c);
    REQUIRE(carried.type == NoteType::Carried);                   // the race story beats pick-ups
    REQUIRE(carried.slot == static_cast<u8>(PartType::Thruster)); // what sets the design apart, not wheels
    REQUIRE(carried.metres == NOTE_MIN_CARRY + 5.0f);
    t.carried[static_cast<u32>(PartType::Thruster)] = NOTE_MIN_CARRY - 1.0f;
    REQUIRE(CreateDesignNote(t, c).slot == static_cast<u8>(PartType::Wheel)); // too little: the wheels then
    t.carried[static_cast<u32>(PartType::Wheel)] = NOTE_MIN_CARRY + 5.0f;
    REQUIRE(CreateDesignNote(t, c).slot ==
            static_cast<u8>(PartType::Wheel)); // wheels win a tie with the core
    t.carried[static_cast<u32>(PartType::Wheel)] = 0.0f;
    REQUIRE(CreateDesignNote(t, c).slot == CORE_SLOT);
    t.hits[static_cast<u32>(PartType::Wheel)] = 100;
    t.hits[CORE_SLOT] = 100;
    REQUIRE(CreateDesignNote(t, c).type == NoteType::Carried); // rolling into rivals is no strike
    t.hits[static_cast<u32>(PartType::Glove)] = NOTE_MIN_HITS - 1;
    REQUIRE(CreateDesignNote(t, c).type == NoteType::Carried); // a couple of hits is not the story
    t.hits[static_cast<u32>(PartType::Glove)] = NOTE_MIN_HITS;
    REQUIRE(CreateDesignNote(t, c).type == NoteType::Hits);
    c.longestAirSeconds = NOTE_MIN_FLIGHT;
    REQUIRE(CreateDesignNote(t, c).type == NoteType::Hits); // a long flight needs a flying part
    c.design.nodes[0] = PartNode{PartType::Balloon, CORE_PARENT, 0, 0, {}};
    c.design.count = 1;
    const DesignNote flight = CreateDesignNote(t, c);
    REQUIRE(flight.type == NoteType::Flight);
    REQUIRE(flight.slot == static_cast<u8>(PartType::Balloon));
    t.knockouts[static_cast<u32>(PartType::Paddle)] = 1;
    const DesignNote ko = CreateDesignNote(t, c);
    REQUIRE(ko.type == NoteType::Knockouts);
    REQUIRE(ko.slot == static_cast<u8>(PartType::Paddle));
    REQUIRE(ko.count == 1);
}

TEST_CASE("design note: a part wins a tie with the core, the core wins when ahead", "[game][match][note]") {
    const Contestant c{};
    PartTally t{};
    t.knockouts[CORE_SLOT] = 2;
    t.knockouts[static_cast<u32>(PartType::Glove)] = 2;
    REQUIRE(CreateDesignNote(t, c).slot == static_cast<u8>(PartType::Glove));
    t.knockouts[CORE_SLOT] = 3;
    REQUIRE(CreateDesignNote(t, c).slot == CORE_SLOT);
    REQUIRE(GetTallySlot(HitWeapon{HitWeaponType::Core}) == CORE_SLOT);
    REQUIRE_FALSE(GetTallySlot(HitWeapon{HitWeaponType::Trap}).has_value()); // no part of the design
    REQUIRE_FALSE(GetTallySlot(HitWeapon{}).has_value());
    REQUIRE(GetTallySlot(HitWeapon{HitWeaponType::Part, PartType::Horn}) == static_cast<u8>(PartType::Horn));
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
        MatchFlow m(CreateDefaultTuning(), o);
        for (u32 round = 0; round < m.State().rounds; ++round) {
            REQUIRE(RunUntil(m, MatchPhase::Results));
            const RoundResult& res = m.State().results[m.State().round];
            const bool isInRace = IsRace(GetContestClock(m.Stage().arena->world).contest);
            for (u32 p = 0; p < m.PlayerCount(); ++p) {
                const DesignNote& note = res.notes[p];
                ++types[static_cast<u32>(note.type)];
                ++rows;
                raceRows += isInRace ? 1u : 0u;
                raceNotes += isInRace && note.type != NoteType::None ? 1u : 0u;
                if (note.type == NoteType::Carried) {
                    REQUIRE(isInRace); // only races credit the parts that carried you
                    REQUIRE(note.metres >= NOTE_MIN_CARRY);
                    REQUIRE(note.metres < 400.0f); // metres driven, not summed positions
                }
                const Contestant* c = FindContestant(m.Stage().arena->world, static_cast<u8>(p));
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
            if (round + 1u < m.State().rounds) {
                REQUIRE(RunUntil(m, MatchPhase::Market));
            } else {
                REQUIRE(RunUntil(m, MatchPhase::Final)); // through the awards, if anyone won one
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
