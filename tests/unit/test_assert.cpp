#include "assert_capture.hpp"
#include "core/assert.hpp"
#include <catch2/catch_test_macros.hpp>

TEST_CASE("PROSTHETIC_ASSERT calls installed handler on failure", "[core][assert]") {
    prosthetic::test::ScopedThrowingAsserts guard;
    REQUIRE_THROWS_AS([] { PROSTHETIC_ASSERT(1 + 1 == 3, "math"); }(), prosthetic::test::AssertFailure);
    REQUIRE_NOTHROW([] { PROSTHETIC_ASSERT(true, "fine"); }());
}
