#include <catch2/catch_test_macros.hpp>

#include "view/craft.hpp"
#include "view/impact_layer.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

void push(EffectFeed& feed, Vec2 at, u8 player, bool broke) {
    ++feed.serial;
    feed.items[feed.serial % feed.items.size()] = Impact{at, player, broke, feed.serial};
}

} // namespace

TEST_CASE("impacts: hits close together share one star", "[game][view]") {
    EffectFeed feed;
    ImpactLayer layer;
    layer.reset(feed);
    for (int i = 0; i < 6; ++i) {
        push(feed, Vec2{0.2f * static_cast<f32>(i), 0.0f}, static_cast<u8>(i % 4), false);
    }
    layer.take(feed);
    REQUIRE(layer.count == 1);

    push(feed, Vec2{8.0f, 0.0f}, 1, false); // far away: its own star
    layer.take(feed);
    REQUIRE(layer.count == 2);
}

TEST_CASE("impacts: a break upgrades a nearby hit star and restarts it", "[game][view]") {
    EffectFeed feed;
    ImpactLayer layer;
    layer.reset(feed);
    push(feed, Vec2{0.0f, 0.0f}, 0, false);
    layer.take(feed);
    layer.sparks[0].age = 0.2f;
    push(feed, Vec2{0.5f, 0.0f}, 2, true);
    layer.take(feed);
    REQUIRE(layer.count == 1);
    REQUIRE(layer.sparks[0].broke);
    REQUIRE(layer.sparks[0].age == 0.0f);
    // Breaks are never swallowed by another break: each lost part shows.
    push(feed, Vec2{0.4f, 0.0f}, 3, true);
    layer.take(feed);
    REQUIRE(layer.count == 2);
}

TEST_CASE("impacts: an old star no longer swallows new hits", "[game][view]") {
    EffectFeed feed;
    ImpactLayer layer;
    layer.reset(feed);
    push(feed, Vec2{0.0f, 0.0f}, 0, false);
    layer.take(feed);
    layer.sparks[0].age = 0.5f;
    push(feed, Vec2{0.1f, 0.0f}, 1, false);
    layer.take(feed);
    REQUIRE(layer.count == 2);
}

TEST_CASE("pointer: inside the field it points at the spot, outside from the nearest edge", "[game][view]") {
    const SDL_FRect field{0.0f, 50.0f, 1280.0f, 600.0f};
    PointerSpot p = pointerSpot(field, Vec2{640.0f, 300.0f}, 30.0f);
    REQUIRE(p.inside);
    REQUIRE(p.at.x == 640.0f);
    p = pointerSpot(field, Vec2{2000.0f, 300.0f}, 30.0f);
    REQUIRE_FALSE(p.inside);
    REQUIRE(p.at.x == 1250.0f);
    REQUIRE(p.at.y == 300.0f);
    REQUIRE(p.dir.x == 1.0f);
    p = pointerSpot(field, Vec2{640.0f, -400.0f}, 30.0f); // flung above the top strip
    REQUIRE_FALSE(p.inside);
    REQUIRE(p.at.y == 80.0f);
    REQUIRE(p.dir.y == -1.0f);
}
