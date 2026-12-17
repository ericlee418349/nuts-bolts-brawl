#include <catch2/catch_test_macros.hpp>

#include <array>

#include "Arena/ReplayArena.hpp"
#include "Ecs/Singleton.hpp"
#include "Match/MatchFlow.hpp"
#include "Replay/InputLog.hpp"
#include "Rig/RigComponents.hpp"
#include "Tuning/Tuning.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

GameEvent MakeFall(u8 fallen, u8 by) {
    return GameEvent{GameEventType::Fall, fallen, Vec2{}, by};
}

bool RunUntil(MatchFlow& m, MatchPhase phase, u64 limit = u64{60} * 300) {
    for (u64 i = 0; i < limit && m.State().phase != phase; ++i) {
        m.Step({});
    }
    return m.State().phase == phase;
}

} // namespace

TEST_CASE("highlight: knockouts outscore broken parts, and the person's moments count more",
          "[game][highlight]") {
    REQUIRE(ComputeMomentScore(MakeFall(2, 1)) >
            ComputeMomentScore(GameEvent{GameEventType::Break, 2, Vec2{}}));
    REQUIRE(ComputeMomentScore(MakeFall(0, 1)) > ComputeMomentScore(MakeFall(2, 1)));
    REQUIRE(ComputeMomentScore(GameEvent{GameEventType::Hit, 2, Vec2{}, 1}) == 0);
    REQUIRE(ComputeMomentScore(GameEvent{GameEventType::Finish, 2, Vec2{}, 2}) == 0); // only first place
}

TEST_CASE("highlight: the window goes round the busiest moments and stays inside the log",
          "[game][highlight]") {
    HighlightReel reel;
    RecordHighlightMoment(reel, GameEvent{GameEventType::Break, 3, Vec2{}}, 100);
    RecordHighlightMoment(reel, MakeFall(2, 1), 1000);
    RecordHighlightMoment(reel, MakeFall(3, 1), 1040); // a double knockout beats a lone one
    RecordHighlightMoment(reel, MakeFall(1, 2), 3000);
    REQUIRE(PickHighlight(reel, 3100));
    REQUIRE(reel.bestMoment.tick == 1040);
    REQUIRE(reel.start == 1040 - HIGHLIGHT_BEFORE);
    REQUIRE(reel.end == 1040 + HIGHLIGHT_AFTER);
    REQUIRE(reel.score == 2 * ComputeMomentScore(MakeFall(2, 1)));

    HighlightReel early;
    RecordHighlightMoment(early, MakeFall(0, 1), 20);
    REQUIRE(PickHighlight(early, 50));
    REQUIRE(early.start == 0);
    REQUIRE(early.end == 50);
    REQUIRE(GetHighlightSeconds(early) > HIGHLIGHT_LEAD + HIGHLIGHT_TAIL);
}

TEST_CASE("highlight: a quiet round shows none", "[game][highlight]") {
    HighlightReel reel;
    RecordHighlightMoment(reel, GameEvent{GameEventType::Break, 3, Vec2{}}, 100);
    RecordHighlightMoment(reel, GameEvent{GameEventType::Hit, 3, Vec2{}, 1}, 120);
    REQUIRE_FALSE(PickHighlight(reel, 500));
}

TEST_CASE("highlight: a full reel keeps the strongest moments", "[game][highlight]") {
    HighlightReel reel;
    for (u32 i = 0; i < HIGHLIGHT_MOMENTS; ++i) {
        RecordHighlightMoment(reel, GameEvent{GameEventType::Break, 3, Vec2{}}, 1000 * i); // one per window
    }
    RecordHighlightMoment(reel, MakeFall(0, 2), 99999);
    REQUIRE(reel.count == HIGHLIGHT_MOMENTS);
    REQUIRE(PickHighlight(reel, 100000));
    REQUIRE(reel.bestMoment.tick == 99999);
}

TEST_CASE("highlight: bots-only matches skip it", "[game][highlight]") {
    MatchOptions o;
    o.isBotsOnly = true;
    o.rounds = 1;
    MatchFlow m(CreateDefaultTuning(), o);
    bool hasSeen = false;
    for (u64 i = 0; i < u64{60} * 300 && m.State().phase != MatchPhase::Results; ++i) {
        m.Step({});
        hasSeen = hasSeen || m.State().phase == MatchPhase::Highlight;
    }
    REQUIRE(m.State().phase == MatchPhase::Results);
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
        MatchFlow m(CreateDefaultTuning(), o);
        REQUIRE(RunUntil(m, MatchPhase::Play));
        m.GetPlayer(HUMAN_SEAT).isHuman = 1; // someone sits down to watch
        REQUIRE(RunUntil(m, MatchPhase::Outro));
        while (m.State().phase == MatchPhase::Outro) {
            m.Step({});
        }
        if (m.State().phase != MatchPhase::Highlight) {
            continue; // a quiet round: straight to the results
        }
        isShown = true;
        const HighlightReel& reel = ecs::GetSingleton<HighlightReel>(m.world);
        const InputLog& log = ecs::GetSingleton<InputLog>(m.Stage().arena->world);
        REQUIRE(reel.score >= HIGHLIGHT_MIN_SCORE);
        REQUIRE(reel.start < reel.end);
        REQUIRE(reel.end <= log.ticks.size());
        REQUIRE(reel.bestMoment.tick >= reel.start);
        REQUIRE(reel.bestMoment.tick < reel.end);
        REQUIRE(m.State().timer == GetHighlightSeconds(reel));
        // What the view shows is the contest itself: re-simulating to the window's end lands on
        // the recorded state.
        std::unique_ptr<Arena> replay = CreateReplayArena(log);
        u64 hash = 0;
        for (u32 i = 0; i < reel.end; ++i) {
            hash = ReplayTick(*replay, log, i);
        }
        REQUIRE(hash == log.ticks[reel.end - 1].hash);
        // Enter skips it.
        m.PushCommand(MatchCommand{MatchCommandType::Continue});
        m.Step({});
        REQUIRE(m.State().phase == MatchPhase::Results);
    }
    REQUIRE(isShown);
}
