#include <catch2/catch_test_macros.hpp>

#include "assert_capture.hpp"
#include "core/hash.hpp"
#include "core/rng.hpp"

TEST_CASE("Pcg32 matches reference sequence", "[core][rng]") {
    prosthetic::Pcg32 r(42u, 54u);
    REQUIRE(r.next() == 0xa15c02b7u);
    REQUIRE(r.next() == 0x7b47f409u);
    REQUIRE(r.next() == 0xba1d3330u);
}

TEST_CASE("Pcg32 nextBelow stays in range", "[core][rng]") {
    prosthetic::Pcg32 r(1, 1);
    for (int i = 0; i < 10000; ++i) REQUIRE(r.nextBelow(7) < 7u);
}

TEST_CASE("Pcg32 nextBelow(0) asserts", "[core][rng]") {
    prosthetic::test::ScopedThrowingAsserts guard;
    prosthetic::Pcg32 r(1, 1);
    REQUIRE_THROWS_AS(r.nextBelow(0), prosthetic::test::AssertFailure);
}

TEST_CASE("Pcg32 nextFloat01 and range stay in bounds", "[core][rng]") {
    prosthetic::Pcg32 r(7, 3);
    for (int i = 0; i < 10000; ++i) {
        const float f = r.nextFloat01();
        REQUIRE(f >= 0.0f);
        REQUIRE(f < 1.0f);
        const float g = r.range(-2.0f, 5.0f);
        REQUIRE(g >= -2.0f);
        REQUIRE(g <= 5.0f); // range() is documented as [lo, hi]: rounding may reach hi
    }
}

TEST_CASE("Pcg32 is deterministic per seed and stream", "[core][rng]") {
    prosthetic::Pcg32 a(99, 5), b(99, 5), c(99, 6);
    bool differs = false;
    for (int i = 0; i < 16; ++i) {
        const prosthetic::u32 x = a.next();
        REQUIRE(x == b.next());
        differs = differs || (x != c.next());
    }
    REQUIRE(differs);
}

TEST_CASE("Fnv1a64 matches reference vectors", "[core][hash]") {
    prosthetic::Fnv1a64 h;
    REQUIRE(h.digest() == 0xcbf29ce484222325ULL);
    h.bytes("a", 1);
    REQUIRE(h.digest() == 0xaf63dc4c8601ec8cULL);
    prosthetic::Fnv1a64 p, n;
    p.value(0.0f);
    n.value(-0.0f);
    REQUIRE(p.digest() == n.digest());
}

TEST_CASE("Fnv1a64 normalises negative zero for doubles and hashes integers by bytes", "[core][hash]") {
    prosthetic::Fnv1a64 p, n;
    p.value(0.0);
    n.value(-0.0);
    REQUIRE(p.digest() == n.digest());

    prosthetic::Fnv1a64 a, b;
    a.value(prosthetic::u8{'a'});
    b.bytes("a", 1);
    REQUIRE(a.digest() == b.digest());

    prosthetic::Fnv1a64 x, y;
    x.value(1.0f);
    y.value(2.0f);
    REQUIRE(x.digest() != y.digest());
}
