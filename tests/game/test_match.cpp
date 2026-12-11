#include <catch2/catch_test_macros.hpp>

#include "ecs/singleton.hpp"
#include "match/match.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_components.hpp"
#include "rig/rig_systems.hpp"
#include "sandbox/sandbox_level.hpp"

using namespace prosthetic;
using namespace prosthetic::game;

namespace {

InputFrame press(u8 buttons) {
    InputFrame f{};
    f.buttons = buttons;
    return f;
}

// Steps with the given frames until the phase is reached (or the tick budget runs out).
bool runUntil(MatchFlow& m, MatchPhase phase, std::array<InputFrame, 4> frames = {}, u64 limit = 60 * 300) {
    for (u64 i = 0; i < limit && m.state().phase != phase; ++i) {
        m.step(frames);
    }
    return m.state().phase == phase;
}

// Lobby with seat 0 joined as a person, then started.
void startWithOnePerson(MatchFlow& m) {
    m.step(std::array<InputFrame, 4>{press(kButtonJump)});
    m.step(std::array<InputFrame, 4>{});
    m.step(std::array<InputFrame, 4>{press(actionButton(0))});
}

} // namespace

TEST_CASE("match: a bots-only match plays every event and scores every placing and vote", "[game][match]") {
    const Tuning t = defaultTuning();
    const MatchSummary s = runHeadlessMatch(t, 5);
    REQUIRE(s.rounds == kDefaultRounds);
    // Ties share the better place, so a round hands out at least the points of four places.
    const u32 perRound = static_cast<u32>(t.placementPoints[0] + t.placementPoints[1] + t.placementPoints[2] +
                                          t.placementPoints[3]);
    REQUIRE(s.placed >= perRound * kDefaultRounds);
    REQUIRE(s.votes > 0);
    REQUIRE(static_cast<u32>(s.scores[0] + s.scores[1] + s.scores[2] + s.scores[3]) ==
            s.placed + s.votes * static_cast<u32>(t.votePoints) + s.awards * static_cast<u32>(t.awardPoints));
    REQUIRE(s.awards > 0);
    // Three different events drawn from all of them.
    std::array<int, kEventCount> seen{};
    for (u32 r = 0; r < s.rounds; ++r) {
        ++seen[static_cast<u32>(s.order[r])];
    }
    for (const int n : seen) {
        REQUIRE(n <= 1);
    }
}

TEST_CASE("match: the same seed plays the same match", "[game][match][determinism]") {
    const Tuning t = defaultTuning();
    const MatchSummary a = runHeadlessMatch(t, 9);
    const MatchSummary b = runHeadlessMatch(t, 9);
    REQUIRE(a.scores == b.scores);
    REQUIRE(a.hash == b.hash);
    REQUIRE(a.ticks == b.ticks);
    const MatchSummary c = runHeadlessMatch(t, 10);
    REQUIRE(c.hash != a.hash);
}

TEST_CASE("match: jump joins the lobby, action 1 starts, empty seats get bots", "[game][match]") {
    MatchFlow m(defaultTuning(), MatchOptions{});
    REQUIRE(m.state().phase == MatchPhase::Lobby);
    m.step(std::array<InputFrame, 4>{InputFrame{}, press(kButtonJump)});
    REQUIRE(m.player(1).joined == 1);
    m.step(std::array<InputFrame, 4>{press(actionButton(0))}); // seat 0 has not joined: ignored
    REQUIRE(m.state().phase == MatchPhase::Lobby);
    m.step(std::array<InputFrame, 4>{InputFrame{}, press(actionButton(0))});
    REQUIRE(m.state().phase == MatchPhase::Build);
    REQUIRE(m.player(1).human == 1);
    REQUIRE(m.player(0).human == 0);
    u32 bots = 0;
    m.world.query<MatchPlayer, BotBrain>().each([&](ecs::Entity, const MatchPlayer& mp, const BotBrain&) {
        REQUIRE(mp.player != 1);
        ++bots;
    });
    REQUIRE(bots == 3);
    REQUIRE(m.stage().bench != nullptr);
}

TEST_CASE("match: the build ends when every person is ready", "[game][match]") {
    MatchFlow m(defaultTuning(), MatchOptions{});
    startWithOnePerson(m);
    REQUIRE(m.state().phase == MatchPhase::Build);
    InputFrame down{};
    down.moveY = -127;
    InputFrame up{};
    up.moveY = 127;
    m.step(std::array<InputFrame, 4>{down}); // test drive
    m.step(std::array<InputFrame, 4>{});
    REQUIRE(m.state().phase == MatchPhase::Build);
    m.step(std::array<InputFrame, 4>{up}); // ready
    REQUIRE(m.state().phase == MatchPhase::Countdown);
    REQUIRE(m.stage().bench == nullptr);
    REQUIRE(m.stage().arena != nullptr);
}

TEST_CASE("match: the budget grows every round and broken parts stay broken", "[game][match]") {
    const Tuning t = defaultTuning();
    MatchOptions o;
    o.botsOnly = true;
    MatchFlow m(t, o);
    REQUIRE(runUntil(m, MatchPhase::Play));
    REQUIRE(m.player(0).budget == t.budget.initial);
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
    REQUIRE(m.player(2).design.count < before);
    REQUIRE(runUntil(m, MatchPhase::Build));
    REQUIRE(m.player(0).budget == t.budget.initial + t.budget.perRound);
}

TEST_CASE("match: the first finisher cuts the clock to the finish rush", "[game][match]") {
    const Tuning t = defaultTuning();
    MatchOptions o;
    o.botsOnly = true;
    MatchFlow m(t, o);
    REQUIRE(runUntil(m, MatchPhase::Play));
    REQUIRE(m.state().timer > t.durations.finishRush + 1.0f);
    EventClock& clock = eventClock(m.stage().arena->world);
    clock.firstFinishTime = clock.time; // someone crosses the line now
    m.step({});
    REQUIRE(m.state().timer <= t.durations.finishRush);
}

TEST_CASE("match: a button held through the outro does not cast a vote", "[game][match][vote]") {
    MatchOptions o;
    o.botsOnly = true;
    o.rounds = 1;
    o.seed = 4;
    MatchFlow m(defaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Outro, {}, 60ull * 60ull * 5ull));
    m.player(0).human = 1;
    std::array<InputFrame, kMaxContestants> held{};
    held[0].buttons = actionButton(0);
    REQUIRE(runUntil(m, MatchPhase::Highlights, held, 60ull * 10ull));
    const VoteState& v = ecs::singleton<VoteState>(m.world);
    REQUIRE(v.category < kVoteCategories);
    m.step(held);
    REQUIRE(v.cast[0][0] == kNoVote);
    m.step({});
    m.step(held); // a real press
    REQUIRE(v.cast[0][0] != kNoVote);
}

TEST_CASE("match: bots never press for a person's seat", "[game][match]") {
    MatchFlow m(defaultTuning(), MatchOptions{});
    startWithOnePerson(m);
    InputFrame down{};
    down.moveY = -127;
    InputFrame up{};
    up.moveY = 127;
    m.step(std::array<InputFrame, 4>{down});
    m.step(std::array<InputFrame, 4>{});
    m.step(std::array<InputFrame, 4>{up});
    REQUIRE(runUntil(m, MatchPhase::Play));
    InputFrame right{};
    right.moveX = 127;
    bool botsPressed = false;
    Arena& arena = *m.stage().arena;
    const f32 x0 = arena.world.get<physics::Pose>(findContestant(arena.world, 0)->rig)->position.x;
    for (int i = 0; i < 120 && m.state().phase == MatchPhase::Play; ++i) {
        m.step(std::array<InputFrame, 4>{right});
        const MatchFrames& f = ecs::singleton<MatchFrames>(m.world);
        REQUIRE(f.frames[0].moveX == 0); // the person's seat has no bot frame
        REQUIRE(f.frames[0].buttons == 0);
        botsPressed = botsPressed || f.frames[1].moveX != 0 || f.frames[2].moveX != 0;
    }
    REQUIRE(botsPressed);
    const Contestant* c = findContestant(arena.world, 0);
    if (arena.world.alive(c->rig)) {
        REQUIRE(arena.world.get<physics::Pose>(c->rig)->position.x != x0);
    }
}

TEST_CASE("match: the final standings order seats by score", "[game][match]") {
    MatchOptions o;
    o.botsOnly = true;
    MatchFlow m(defaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Final, {}, 60ull * 60ull * 20ull));
    const auto order = m.standings();
    for (u32 i = 0; i + 1 < m.players(); ++i) {
        REQUIRE(m.player(order[i]).score >= m.player(order[i + 1]).score);
    }
}

TEST_CASE("match: goals and knockouts reach the announcement feed", "[game][match]") {
    // The first seed whose match opens with the heist.
    MatchOptions o;
    o.botsOnly = true;
    std::unique_ptr<MatchFlow> flow;
    for (o.seed = 1; o.seed < 40; ++o.seed) {
        flow = std::make_unique<MatchFlow>(defaultTuning(), o);
        REQUIRE(runUntil(*flow, MatchPhase::Play));
        if (eventClock(flow->stage().arena->world).id == EventId::Heist) {
            break;
        }
    }
    MatchFlow& m = *flow;
    REQUIRE(eventClock(m.stage().arena->world).id == EventId::Heist);
    HeistState& h = ecs::singleton<HeistState>(m.stage().arena->world);
    h.lastTouch = 3;
    b2Body_SetTransform(m.stage().arena->world.get<physics::RigidBody>(h.ball)->id, b2Vec2{18.0f, 1.5f},
                        b2Rot_identity);
    const u32 before = ecs::singleton<MatchFeed>(m.world).serial;
    m.step({});
    const MatchFeed& feed = ecs::singleton<MatchFeed>(m.world);
    REQUIRE(feed.serial == before + 1);
    const Announcement& a = feed.items[feed.serial % feed.items.size()];
    REQUIRE(a.type == GameEventType::Goal);
    REQUIRE(a.player == 3);
}

TEST_CASE("match: a one-round match goes straight to the final standings", "[game][match]") {
    MatchOptions o;
    o.botsOnly = true;
    o.rounds = 1;
    MatchFlow m(defaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Final, {}, 60ull * 60ull * 5ull));
    REQUIRE(m.state().round == 1);
}

TEST_CASE("match: highlights come after the event and votes become points", "[game][match][vote]") {
    MatchOptions o;
    o.botsOnly = true;
    o.rounds = 1;
    o.seed = 4;
    MatchFlow m(defaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Highlights, {}, 60ull * 60ull * 5ull));
    const VoteState& v = ecs::singleton<VoteState>(m.world);
    REQUIRE(v.pick.count >= 2);
    REQUIRE(runUntil(m, MatchPhase::Results, {}, 60ull * 60ull));
    // Every seat voted (or abstained) in every category, never for its own clip.
    u32 cast = 0;
    for (u32 p = 0; p < m.players(); ++p) {
        for (u32 k = 0; k < kVoteCategories; ++k) {
            const u8 vote = v.cast[p][k];
            REQUIRE(vote != kNoVote);
            if (vote < kMaxClips) {
                REQUIRE(v.pick.clips[vote].player != p);
                ++cast;
            }
        }
    }
    REQUIRE(cast > 0);
    const RoundResult& r = m.state().results[0];
    u32 votes = 0;
    for (u32 p = 0; p < m.players(); ++p) {
        votes += r.votes[p];
        REQUIRE(m.player(p).score == r.gains[p] + r.votes[p]); // votePoints is 1
    }
    REQUIRE(votes == cast);
}

TEST_CASE("match: a person votes with left/right and action 1", "[game][match][vote]") {
    MatchOptions o;
    o.botsOnly = true;
    o.rounds = 1;
    o.seed = 4;
    MatchFlow m(defaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Highlights, {}, 60ull * 60ull * 5ull));
    // Hand seat 0 to a person from here on.
    m.player(0).human = 1;
    const VoteState& v = ecs::singleton<VoteState>(m.world);
    const u8 first = v.cursor[0];
    REQUIRE(first < v.pick.count);
    REQUIRE(v.pick.clips[first].player != 0);
    std::array<InputFrame, kMaxContestants> in{};
    in[0].moveX = 127;
    m.step(in); // move right once
    in[0].moveX = 0;
    m.step(in);
    const u8 moved = v.cursor[0];
    REQUIRE(v.pick.clips[moved].player != 0);
    in[0].buttons = actionButton(0);
    m.step(in);
    REQUIRE(v.cast[0][0] == moved);
}

TEST_CASE("match: with fewer than two clips the vote is skipped", "[game][match][vote]") {
    MatchOptions o;
    o.botsOnly = true;
    o.rounds = 1;
    MatchFlow m(defaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Outro, {}, 60ull * 60ull * 5ull));
    ecs::singleton<HighlightLog>(m.stage().arena->world).items.clear();
    REQUIRE(runUntil(m, MatchPhase::Results, {}, 60ull * 10ull));
    REQUIRE(m.state().results[0].votes == std::array<u16, kMaxContestants>{});
}

TEST_CASE("market: the lowest score picks first, ties by seat", "[game][match]") {
    REQUIRE(marketOrder({9, 3, 5, 3}, 4) == std::array<u8, kMaxContestants>{1, 3, 2, 0});
    REQUIRE(marketOrder({2, 1, 0, 0}, 2) == std::array<u8, kMaxContestants>{1, 0, 2, 3});
}

TEST_CASE("market: a coupon takes the discount off the first bought part of its type", "[game][match]") {
    const Tuning t = defaultTuning();
    Blueprint bp;
    i32 n = kNoNode;
    REQUIRE(addPart(bp, kCoreParent, 0, PartType::Glove, &n) == EditResult::Ok);
    REQUIRE(addPart(bp, kCoreParent, 4, PartType::Glove, &n) == EditResult::Ok);
    const f32 glove = t.parts[static_cast<u32>(PartType::Glove)].cost;
    REQUIRE(paidParts(bp, PartType::Glove) == 2);
    REQUIRE(couponDiscount(bp, t, Coupon{PartType::Glove, 0}) == glove * t.market.discount);
    REQUIRE(couponDiscount(bp, t, Coupon{PartType::Glove, 1}) == glove * t.market.discount);
    REQUIRE(couponDiscount(bp, t, Coupon{PartType::Glove, 2}) == 0.0f); // nothing new bought
    REQUIRE(couponDiscount(bp, t, Coupon{PartType::Wheel, 0}) == 0.0f);
    REQUIRE(couponDiscount(bp, t, Coupon{}) == 0.0f);
    markFree(bp); // picked-up parts were never bought
    REQUIRE(couponDiscount(bp, t, Coupon{PartType::Glove, 0}) == 0.0f);
}

TEST_CASE("awards: ties go to the lower total, zero values win nothing", "[game][match]") {
    std::array<AwardStats, kMaxContestants> stats{};
    stats[0].breaks = 4;
    stats[2].breaks = 4; // same as P1, but P3 has fewer points
    stats[1].votes = 5;  // best supporting needs no event wins...
    stats[1].wins = 1;   // ...so P2 is out
    stats[3].votes = 2;
    stats[0].longestAir = 1.5f;
    stats[3].falls = 1;
    const AwardState a = computeAwards(stats, {10, 3, 6, 1}, 4);
    REQUIRE(a.count == 4); // nobody dropped anything as a ghost
    REQUIRE(a.awards[0].kind == AwardKind::MostBroken);
    REQUIRE(a.awards[0].player == 2);
    REQUIRE(a.awards[1].kind == AwardKind::FrequentFlyer);
    REQUIRE(a.awards[1].player == 0);
    REQUIRE(a.awards[2].kind == AwardKind::BestSupporting);
    REQUIRE(a.awards[2].player == 3);
    REQUIRE(a.awards[3].kind == AwardKind::Daredevil);
    REQUIRE(computeAwards({}, {}, 4).count == 0);
}

TEST_CASE("market: bots buy between events and spend the discount", "[game][match]") {
    MatchOptions o;
    o.botsOnly = true;
    o.seed = 3;
    MatchFlow m(defaultTuning(), o);
    REQUIRE(runUntil(m, MatchPhase::Market));
    const MarketState& mk = ecs::singleton<MarketState>(m.world);
    std::array<u16, kMaxContestants> scores{};
    for (u32 p = 0; p < 4; ++p) {
        scores[p] = m.player(p).score;
    }
    REQUIRE(mk.order == marketOrder(scores, 4));
    REQUIRE(runUntil(m, MatchPhase::Build));
    u32 coupons = 0;
    for (u32 p = 0; p < 4; ++p) {
        coupons += m.player(p).coupon != PartType::Count ? 1u : 0u;
    }
    REQUIRE(coupons == kMarketOffers); // three offers, four players: the leader goes without
    REQUIRE(m.player(mk.order[3]).coupon == PartType::Count);
}

TEST_CASE("awards: an event winner is never the best supporting player", "[game][match]") {
    for (u64 seed : {1ull, 3ull}) {
        MatchOptions o;
        o.botsOnly = true;
        o.seed = seed;
        o.rounds = 1;
        MatchFlow m(defaultTuning(), o);
        REQUIRE(runUntil(m, MatchPhase::Final, {}, 60 * 200));
        const u8 winner = m.state().results[0].ranking.order[0];
        const AwardState& a = ecs::singleton<AwardState>(m.world);
        for (u32 i = 0; i < a.count; ++i) {
            if (a.awards[i].kind == AwardKind::BestSupporting) {
                REQUIRE(a.awards[i].player != winner);
            }
        }
    }
}
