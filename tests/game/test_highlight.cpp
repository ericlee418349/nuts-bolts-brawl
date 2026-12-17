#include <catch2/catch_test_macros.hpp>

#include <array>

#include "arena/replay_arena.hpp"
#include "ecs/singleton.hpp"
#include "match/match.hpp"
#include "replay/input_log.hpp"
#include "rig/rig_components.hpp"
#include "tuning/tuning.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

GameEvent makeFall(u8 fallen, u8 by) {
    return GameEvent{GameEventType::Fall, fallen, Vec2{}, by};
}

bool runUntil(MatchFlow& m, MatchPhase phase, u64 limit = u64{60} * 300) {
    for (u64 i = 0; i < limit && m.state().phase != phase; ++i) {
        m.step({});
    }
    return m.state().phase == phase;
}

} // namespace

TEST_CASE("highlight: knockouts outscore broken parts, and the person's moments count more",
          "[game][highlight]") {
    REQUIRE(computeMomentScore(makeFall(2, 1)) >
            computeMomentScore(GameEvent{GameEventType::Break, 2, Vec2{}}));
    REQUIRE(computeMomentScore(makeFall(0, 1)) > computeMomentScore(makeFall(2, 1)));
    REQUIRE(computeMomentScore(GameEvent{GameEventType::Hit, 2, Vec2{}, 1}) == 0);
    REQUIRE(computeMomentScore(GameEvent{GameEventType::Finish, 2, Vec2{}, 2}) == 0); // only first place
}

TEST_CASE("highlight: the window goes round the busiest moments and stays inside the log",
          "[game][highlight]") {
    HighlightReel reel;
    recordHighlightMoment(reel, GameEvent{GameEventType::Break, 3, Vec2{}}, 100);
    recordHighlightMoment(reel, makeFall(2, 1), 1000);
    recordHighlightMoment(reel, makeFall(3, 1), 1040); // a double knockout beats a lone one
    recordHighlightMoment(reel, makeFall(1, 2), 3000);
    REQUIRE(pickHighlight(reel, 3100));
    REQUIRE(reel.bestMoment.tick == 1040);
    REQUIRE(reel.start == 1040 - kHighlightBefore);
    REQUIRE(reel.end == 1040 + kHighlightAfter);
    REQUIRE(reel.score == 2 * computeMomentScore(makeFall(2, 1)));

    HighlightReel early;
    recordHighlightMoment(early, makeFall(0, 1), 20);
    REQUIRE(pickHighlight(early, 50));
    REQUIRE(early.start == 0);
    REQUIRE(early.end == 50);
    REQUIRE(getHighlightSeconds(early) > kHighlightLead + kHighlightTail);
}

TEST_CASE("highlight: a quiet round shows none", "[game][highlight]") {
    HighlightReel reel;
    recordHighlightMoment(reel, GameEvent{GameEventType::Break, 3, Vec2{}}, 100);
    recordHighlightMoment(reel, GameEvent{GameEventType::Hit, 3, Vec2{}, 1}, 120);
    REQUIRE_FALSE(pickHighlight(reel, 500));
}

TEST_CASE("highlight: a full reel keeps the strongest moments", "[game][highlight]") {
    HighlightReel reel;
    for (u32 i = 0; i < kHighlightMoments; ++i) {
        recordHighlightMoment(reel, GameEvent{GameEventType::Break, 3, Vec2{}}, 1000 * i); // one per window
    }
    recordHighlightMoment(reel, makeFall(0, 2), 99999);
    REQUIRE(reel.count == kHighlightMoments);
    REQUIRE(pickHighlight(reel, 100000));
    REQUIRE(reel.bestMoment.tick == 99999);
}

TEST_CASE("highlight: bots-only matches skip it", "[game][highlight]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.rounds = 1;
    MatchFlow m(createDefaultTuning(), o);
    bool hasSeen = false;
    for (u64 i = 0; i < u64{60} * 300 && m.state().phase != MatchPhase::Results; ++i) {
        m.step({});
        hasSeen = hasSeen || m.state().phase == MatchPhase::Highlight;
    }
    REQUIRE(m.state().phase == MatchPhase::Results);
    REQUIRE_FALSE(hasSeen);
}

TEST_CASE("highlight: with a person watching, the window replays to the recorded state",
          "[game][highlight]") {
    bool isShown = false;
    for (u64 seed = 1; seed <= 6 && !isShown; ++seed) {
        MatchOptions o;
        o.isBotsOnly = true;
        o.rounds = 1;
        o.seed = seed;
        MatchFlow m(createDefaultTuning(), o);
        REQUIRE(runUntil(m, MatchPhase::Play));
        m.getPlayer(kHumanSeat).isHuman = 1; // someone sits down to watch
        REQUIRE(runUntil(m, MatchPhase::Outro));
        while (m.state().phase == MatchPhase::Outro) {
            m.step({});
        }
        if (m.state().phase != MatchPhase::Highlight) {
            continue; // a quiet round: straight to the results
        }
        isShown = true;
        const HighlightReel& reel = ecs::getSingleton<HighlightReel>(m.world);
        const InputLog& log = ecs::getSingleton<InputLog>(m.stage().arena->world);
        REQUIRE(reel.score >= kHighlightMinScore);
        REQUIRE(reel.start < reel.end);
        REQUIRE(reel.end <= log.ticks.size());
        REQUIRE(reel.bestMoment.tick >= reel.start);
        REQUIRE(reel.bestMoment.tick < reel.end);
        REQUIRE(m.state().timer == getHighlightSeconds(reel));
        // What the view shows is the contest itself: re-simulating to the window's end lands on
        // the recorded state.
        std::unique_ptr<Arena> replay = createReplayArena(log);
        u64 hash = 0;
        for (u32 i = 0; i < reel.end; ++i) {
            hash = replayTick(*replay, log, i);
        }
        REQUIRE(hash == log.ticks[reel.end - 1].hash);
        // Enter skips it.
        m.pushCommand(MatchCommand{MatchCommandType::Continue});
        m.step({});
        REQUIRE(m.state().phase == MatchPhase::Results);
    }
    REQUIRE(isShown);
}
