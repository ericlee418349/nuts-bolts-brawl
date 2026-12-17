#include <catch2/catch_test_macros.hpp>

#include <type_traits>

#include "core/math.hpp"

using nuts_bolts::Vec2;

TEST_CASE("Vec2 is a trivially copyable 8-byte aggregate", "[core][math]") {
    STATIC_REQUIRE(sizeof(Vec2) == 8);
    STATIC_REQUIRE(std::is_trivially_copyable_v<Vec2>);
    STATIC_REQUIRE(std::is_aggregate_v<Vec2>);
}

TEST_CASE("Vec2 arithmetic", "[core][math]") {
    STATIC_REQUIRE(Vec2{1, 2} + Vec2{3, 4} == Vec2{4, 6});
    STATIC_REQUIRE(Vec2{3, 4} - Vec2{1, 2} == Vec2{2, 2});
    STATIC_REQUIRE(Vec2{1, -2} * 2.0f == Vec2{2, -4});
    STATIC_REQUIRE(2.0f * Vec2{1, -2} == Vec2{2, -4});
    STATIC_REQUIRE(nuts_bolts::Dot(Vec2{1, 2}, Vec2{3, 4}) == 11.0f);
    STATIC_REQUIRE(nuts_bolts::LengthSq(Vec2{3, 4}) == 25.0f);

    Vec2 v{1, 1};
    v += Vec2{0.5f, -2.0f};
    REQUIRE(v == Vec2{1.5f, -1.0f});
}

TEST_CASE("wrap keeps values in the half-open range lo..hi", "[core][math]") {
    STATIC_REQUIRE(nuts_bolts::Wrap(0.0f, -100.0f, 100.0f) == 0.0f);
    STATIC_REQUIRE(nuts_bolts::Wrap(100.0f, -100.0f, 100.0f) == -100.0f); // hi is exclusive
    STATIC_REQUIRE(nuts_bolts::Wrap(-100.0f, -100.0f, 100.0f) == -100.0f);
    STATIC_REQUIRE(nuts_bolts::Wrap(101.5f, -100.0f, 100.0f) == -98.5f);
    STATIC_REQUIRE(nuts_bolts::Wrap(-100.5f, -100.0f, 100.0f) == 99.5f);
}
