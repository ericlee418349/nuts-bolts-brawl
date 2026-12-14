#include "assert_capture.hpp"
#include "core/assert.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("NUTS_BOLTS_ASSERT calls installed handler on failure", "[core][assert]") {
    nuts_bolts::test::ScopedThrowingAsserts guard;
    REQUIRE_THROWS_AS([] { NUTS_BOLTS_ASSERT(1 + 1 == 3, "math"); }(), nuts_bolts::test::AssertFailure);
    REQUIRE_NOTHROW([] { NUTS_BOLTS_ASSERT(true, "fine"); }());
}
