#include <catch2/catch_test_macros.hpp>

#include "assert_capture.hpp"
#include "core/hash.hpp"
#include "core/rng.hpp"

TEST_CASE("Pcg32 matches reference sequence", "[core][rng]") {
    nuts_bolts::Pcg32 r(42u, 54u);
    REQUIRE(r.next() == 0xa15c02b7u);
    REQUIRE(r.next() == 0x7b47f409u);
    REQUIRE(r.next() == 0xba1d3330u);
}

TEST_CASE("Pcg32 nextBelow stays in range", "[core][rng]") {
    nuts_bolts::Pcg32 r(1, 1);
    for (int i = 0; i < 10000; ++i) REQUIRE(r.nextBelow(7) < 7u);
}

TEST_CASE("Pcg32 nextBelow(0) asserts", "[core][rng]") {
    nuts_bolts::test::ScopedThrowingAsserts guard;
    nuts_bolts::Pcg32 r(1, 1);
    REQUIRE_THROWS_AS(r.nextBelow(0), nuts_bolts::test::AssertFailure);
}

TEST_CASE("Pcg32 nextFloat01 and range stay in bounds", "[core][rng]") {
    nuts_bolts::Pcg32 r(7, 3);
    for (int i = 0; i < 10000; ++i) {
        const float f = r.nextFloat01();
        REQUIRE(f >= 0.0f);
        REQUIRE(f < 1.0f);
        const float g = r.nextInRange(-2.0f, 5.0f);
        REQUIRE(g >= -2.0f);
        REQUIRE(g <= 5.0f); // nextInRange() is documented as [lo, hi]: rounding may reach hi
    }
}

TEST_CASE("Pcg32 is deterministic per seed and stream", "[core][rng]") {
    nuts_bolts::Pcg32 a(99, 5), b(99, 5), c(99, 6);
    bool isDifferent = false;
    for (int i = 0; i < 16; ++i) {
        const nuts_bolts::u32 x = a.next();
        REQUIRE(x == b.next());
        isDifferent = isDifferent || (x != c.next());
    }
    REQUIRE(isDifferent);
}

TEST_CASE("Fnv1a64 matches reference vectors", "[core][hash]") {
    nuts_bolts::Fnv1a64 h;
    REQUIRE(h.digest() == 0xcbf29ce484222325ULL);
    h.addBytes("a", 1);
    REQUIRE(h.digest() == 0xaf63dc4c8601ec8cULL);
    nuts_bolts::Fnv1a64 p, n;
    p.addValue(0.0f);
    n.addValue(-0.0f);
    REQUIRE(p.digest() == n.digest());
}

TEST_CASE("Fnv1a64 normalises negative zero for doubles and hashes integers by bytes", "[core][hash]") {
    nuts_bolts::Fnv1a64 p, n;
    p.addValue(0.0);
    n.addValue(-0.0);
    REQUIRE(p.digest() == n.digest());

    nuts_bolts::Fnv1a64 a, b;
    a.addValue(nuts_bolts::u8{'a'});
    b.addBytes("a", 1);
    REQUIRE(a.digest() == b.digest());

    nuts_bolts::Fnv1a64 x, y;
    x.addValue(1.0f);
    y.addValue(2.0f);
    REQUIRE(x.digest() != y.digest());
}
