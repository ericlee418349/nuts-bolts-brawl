#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <limits>

#include "assert_capture.hpp"
#include "core/fixed_step_clock.hpp"

using nuts_bolts::test::AssertFailure;
using nuts_bolts::test::ScopedThrowingAsserts;

TEST_CASE("FixedStepClock emits whole steps and keeps remainder", "[core][clock]") {
    nuts_bolts::FixedStepClock c(0.01, 5);
    REQUIRE(c.advance(0.025) == 2);
    REQUIRE(c.alpha() == Catch::Approx(0.5));
    REQUIRE(c.advance(0.005) == 1);
    REQUIRE(c.tickCount() == 3);
}

TEST_CASE("FixedStepClock caps catch-up after a long stall", "[core][clock]") {
    nuts_bolts::FixedStepClock c(1.0 / 60.0, 5);
    REQUIRE(c.advance(10.0) == 5);
    REQUIRE(c.alpha() < 1.0);
    REQUIRE(c.advance(1.0 / 60.0) == 1); // the dropped time is not caught up later
}

TEST_CASE("FixedStepClock treats negative frame time as zero", "[core][clock]") {
    nuts_bolts::FixedStepClock c(0.01, 5);
    REQUIRE(c.advance(-1.0) == 0);
    REQUIRE(c.alpha() == 0.0);
    REQUIRE(c.tickCount() == 0);
}

TEST_CASE("FixedStepClock validates construction", "[core][clock]") {
    ScopedThrowingAsserts guard;
    REQUIRE_THROWS_AS(nuts_bolts::FixedStepClock(0.0, 5), AssertFailure);
    REQUIRE_THROWS_AS(nuts_bolts::FixedStepClock(-0.01, 5), AssertFailure);
    REQUIRE_THROWS_AS(nuts_bolts::FixedStepClock(0.01, 0), AssertFailure);
    REQUIRE(nuts_bolts::FixedStepClock(0.02, 1).tickSeconds() == 0.02);
}

TEST_CASE("FixedStepClock rejects non-finite frame time", "[core][clock]") {
    ScopedThrowingAsserts asserts;
    nuts_bolts::FixedStepClock c(0.01, 5);
    REQUIRE(c.advance(0.025) == 2);
    const double alpha = c.alpha();
    REQUIRE_THROWS_AS(c.advance(std::numeric_limits<double>::infinity()), AssertFailure);
    REQUIRE_THROWS_AS(c.advance(-std::numeric_limits<double>::infinity()), AssertFailure);
    REQUIRE_THROWS_AS(c.advance(std::numeric_limits<double>::quiet_NaN()), AssertFailure);
    // The clock is unchanged and keeps working.
    REQUIRE(c.tickCount() == 2);
    REQUIRE(c.alpha() == alpha);
    REQUIRE(c.advance(0.005) == 1);
    REQUIRE(c.tickCount() == 3);
}
