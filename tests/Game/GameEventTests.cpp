#include <catch2/catch_test_macros.hpp>

#include <variant>

#include "Arena/Arena.hpp"
#include "Arena/GameEvents.hpp"
#include "Ecs/EventWorld.hpp"
#include "Match/ArenaEventReaders.hpp"
#include "Match/MatchFeeds.hpp"
#include "Tuning/Tuning.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

TEST_CASE("events: who an event is about, and who caused it", "[game][events]") {
    const GameEvent fall = FallEvent{2, Vec2{}, std::nullopt};
    REQUIRE(GetEventPlayer(fall) == 2);
    REQUIRE(GetEventKnocker(fall) == NO_PLAYER);
    REQUIRE(GetEventKnocker(GameEvent{FallEvent{2, Vec2{}, Knockout{0, HitWeapon{}}}}) == 0);

    REQUIRE(GetEventPlayer(GameEvent{OwnGoalEvent{Vec2{}}}) == NO_PLAYER);
    const GameEvent finish = FinishEvent{3, 1, Vec2{}};
    REQUIRE(GetEventPlayer(finish) == 3);
    REQUIRE(GetEventKnocker(finish) == NO_PLAYER); // the place is no seat
}

TEST_CASE("events: the sound feed gets every type in the order it happened", "[game][events]") {
    Arena arena(CreateDefaultTuning(), ArenaOptions{10.0f});
    ecs::SendEvent(arena.world, BreakEvent{1, PartType::Arm, Vec2{}});
    ecs::SendEvent(arena.world, JumpEvent{0, Vec2{}});
    ecs::SendEvent(arena.world, BreakEvent{2, PartType::Wheel, Vec2{}});

    SoundFeed feed;
    FeedSounds(feed, arena.world);
    REQUIRE(feed.serial == 3);
    REQUIRE(std::get<BreakEvent>(feed.items[1].event).player == 1);
    REQUIRE(std::holds_alternative<JumpEvent>(feed.items[2].event));
    REQUIRE(std::get<BreakEvent>(feed.items[3].event).part == PartType::Wheel);
}
