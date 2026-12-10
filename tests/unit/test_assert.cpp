#include <catch2/catch_test_macros.hpp>
#include "core/assert.hpp"

namespace {
struct AssertFailure { const char* expr; };
void throwingHandler(const char*, int, const char* expr, const char*) { throw AssertFailure{expr}; }
}

TEST_CASE("PO_ASSERT calls installed handler on failure", "[core][assert]") {
    auto old = po::setAssertHandler(&throwingHandler);
    REQUIRE_THROWS_AS([] { PO_ASSERT(1 + 1 == 3, "math"); }(), AssertFailure);
    REQUIRE_NOTHROW([] { PO_ASSERT(true, "fine"); }());
    po::setAssertHandler(old);
}
