#include <catch2/catch_test_macros.hpp>

#include "view/craft.hpp"
#include "view/impact_layer.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

void pushImpact(EffectFeed& feed, Vec2 at, u8 player, bool isBreak) {
    ++feed.serial;
    feed.items[feed.serial % feed.items.size()] = Impact{at, player, isBreak, feed.serial};
}

} // namespace

TEST_CASE("impacts: hits close together share one star", "[game][view]") {
    EffectFeed feed;
    ImpactLayer layer;
    layer.reset(feed);
    for (int i = 0; i < 6; ++i) {
        pushImpact(feed, Vec2{0.2f * static_cast<f32>(i), 0.0f}, static_cast<u8>(i % 4), false);
    }
    layer.takeImpacts(feed);
    REQUIRE(layer.count == 1);

    pushImpact(feed, Vec2{8.0f, 0.0f}, 1, false); // far away: its own star
    layer.takeImpacts(feed);
    REQUIRE(layer.count == 2);
}

TEST_CASE("impacts: a break upgrades a nearby hit star and restarts it", "[game][view]") {
    EffectFeed feed;
    ImpactLayer layer;
    layer.reset(feed);
    pushImpact(feed, Vec2{0.0f, 0.0f}, 0, false);
    layer.takeImpacts(feed);
    layer.sparks[0].ageSeconds = 0.2f;
    pushImpact(feed, Vec2{0.5f, 0.0f}, 2, true);
    layer.takeImpacts(feed);
    REQUIRE(layer.count == 1);
    REQUIRE(layer.sparks[0].isBreak);
    REQUIRE(layer.sparks[0].ageSeconds == 0.0f);
    // Breaks are never swallowed by another break: each lost part shows.
    pushImpact(feed, Vec2{0.4f, 0.0f}, 3, true);
    layer.takeImpacts(feed);
    REQUIRE(layer.count == 2);
}

TEST_CASE("impacts: an old star no longer swallows new hits", "[game][view]") {
    EffectFeed feed;
    ImpactLayer layer;
    layer.reset(feed);
    pushImpact(feed, Vec2{0.0f, 0.0f}, 0, false);
    layer.takeImpacts(feed);
    layer.sparks[0].ageSeconds = 0.5f;
    pushImpact(feed, Vec2{0.1f, 0.0f}, 1, false);
    layer.takeImpacts(feed);
    REQUIRE(layer.count == 2);
}

TEST_CASE("pointer: inside the field it points at the spot, outside from the nearest edge", "[game][view]") {
    const SDL_FRect field{0.0f, 50.0f, 1280.0f, 600.0f};
    PointerSpot p = findPointerSpot(field, Vec2{640.0f, 300.0f}, 30.0f);
    REQUIRE(p.isInside);
    REQUIRE(p.position.x == 640.0f);
    p = findPointerSpot(field, Vec2{2000.0f, 300.0f}, 30.0f);
    REQUIRE_FALSE(p.isInside);
    REQUIRE(p.position.x == 1250.0f);
    REQUIRE(p.position.y == 300.0f);
    REQUIRE(p.direction.x == 1.0f);
    p = findPointerSpot(field, Vec2{640.0f, -400.0f}, 30.0f); // flung above the top strip
    REQUIRE_FALSE(p.isInside);
    REQUIRE(p.position.y == 80.0f);
    REQUIRE(p.direction.y == -1.0f);
}
