#include <catch2/catch_test_macros.hpp>
#include <stdexcept>
#include <type_traits>
#include <vector>

#include "assert_capture.hpp"
#include "core/fixed_vector.hpp"
#include "lifetime_tracker.hpp"

TEST_CASE("FixedVector constructs and destroys exactly once", "[core][fixedvector]") {
    using prosthetic::test::LifetimeTracker;
    LifetimeTracker::reset();
    {
        prosthetic::FixedVector<LifetimeTracker, 4> v;
        v.emplace_back();
        v.emplace_back();
        v.emplace_back();
        v.eraseSwap(0);
        REQUIRE(v.size() == 2);
        REQUIRE(LifetimeTracker::alive() == 2);
        auto copy = v;
        REQUIRE(LifetimeTracker::alive() == 4);
    }
    REQUIRE(LifetimeTracker::alive() == 0);
}

TEST_CASE("FixedVector ordered erase keeps order", "[core][fixedvector]") {
    prosthetic::FixedVector<int, 8> v;
    for (int i = 0; i < 5; ++i) v.push_back(i);
    v.erase(1);
    REQUIRE(std::vector<int>(v.begin(), v.end()) == std::vector<int>{0, 2, 3, 4});
}

TEST_CASE("FixedVector overflow asserts", "[core][fixedvector]") {
    prosthetic::test::ScopedThrowingAsserts guard;
    prosthetic::FixedVector<int, 2> v;
    v.push_back(1);
    v.push_back(2);
    REQUIRE(v.full());
    REQUIRE_THROWS(v.push_back(3));
    REQUIRE(v.size() == 2);
}

TEST_CASE("FixedVector move and assignment keep lifetimes balanced", "[core][fixedvector]") {
    using prosthetic::test::LifetimeTracker;
    LifetimeTracker::reset();
    {
        prosthetic::FixedVector<LifetimeTracker, 4> a;
        a.emplace_back();
        a.emplace_back();
        prosthetic::FixedVector<LifetimeTracker, 4> b(std::move(a));
        REQUIRE(b.size() == 2);
        prosthetic::FixedVector<LifetimeTracker, 4> c;
        c.emplace_back();
        c = b;
        REQUIRE(c.size() == 2);
        c = std::move(b);
        a.clear();
    }
    REQUIRE(LifetimeTracker::alive() == 0);
}

TEST_CASE("FixedVector copy constructor cleans up when an element copy throws", "[core][fixedvector]") {
    using prosthetic::test::LifetimeTracker;
    using prosthetic::test::ThrowOnCopy;
    LifetimeTracker::reset();
    {
        prosthetic::FixedVector<ThrowOnCopy, 8> src;
        for (int i = 0; i < 5; ++i) {
            src.emplace_back(i);
        }
        const int alive = LifetimeTracker::alive();
        ThrowOnCopy::copiesBeforeThrow = 2; // the third copy throws
        using Vec = prosthetic::FixedVector<ThrowOnCopy, 8>;
        REQUIRE_THROWS_AS(Vec(src), std::runtime_error);
        ThrowOnCopy::copiesBeforeThrow = -1;
        REQUIRE(LifetimeTracker::alive() == alive); // the two finished copies were destroyed
    }
    REQUIRE(LifetimeTracker::alive() == 0);
}

TEST_CASE("FixedVector move operations propagate noexcept", "[core][fixedvector]") {
    struct ThrowingMove {
        ThrowingMove() = default;
        ThrowingMove(ThrowingMove&&) noexcept(false) {}
        ThrowingMove& operator=(ThrowingMove&&) noexcept(false) { return *this; }
    };
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<prosthetic::FixedVector<int, 4>>);
    STATIC_REQUIRE(std::is_nothrow_move_assignable_v<prosthetic::FixedVector<int, 4>>);
    STATIC_REQUIRE_FALSE(std::is_nothrow_move_constructible_v<prosthetic::FixedVector<ThrowingMove, 4>>);
    STATIC_REQUIRE_FALSE(std::is_nothrow_move_assignable_v<prosthetic::FixedVector<ThrowingMove, 4>>);
}
