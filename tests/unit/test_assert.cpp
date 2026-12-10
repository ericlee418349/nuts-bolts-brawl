#include "assert_capture.hpp"
#include "core/assert.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("PO_ASSERT calls installed handler on failure", "[core][assert]") {
    po::test::ScopedThrowingAsserts guard;
    REQUIRE_THROWS_AS([] { PO_ASSERT(1 + 1 == 3, "math"); }(), po::test::AssertFailure);
    REQUIRE_NOTHROW([] { PO_ASSERT(true, "fine"); }());
}
