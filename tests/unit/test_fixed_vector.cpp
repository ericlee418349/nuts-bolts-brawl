#include <catch2/catch_test_macros.hpp>
#include <vector>

#include "assert_capture.hpp"
#include "core/fixed_vector.hpp"
#include "lifetime_tracker.hpp"

TEST_CASE("FixedVector constructs and destroys exactly once", "[core][fixedvector]") {
    using po::test::LifetimeTracker;
    LifetimeTracker::reset();
    {
        po::FixedVector<LifetimeTracker, 4> v;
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
    po::FixedVector<int, 8> v;
    for (int i = 0; i < 5; ++i) v.push_back(i);
    v.erase(1);
    REQUIRE(std::vector<int>(v.begin(), v.end()) == std::vector<int>{0, 2, 3, 4});
}

TEST_CASE("FixedVector overflow asserts", "[core][fixedvector]") {
    po::test::ScopedThrowingAsserts guard;
    po::FixedVector<int, 2> v;
    v.push_back(1);
    v.push_back(2);
    REQUIRE(v.full());
    REQUIRE_THROWS(v.push_back(3));
    REQUIRE(v.size() == 2);
}

TEST_CASE("FixedVector move and assignment keep lifetimes balanced", "[core][fixedvector]") {
    using po::test::LifetimeTracker;
    LifetimeTracker::reset();
    {
        po::FixedVector<LifetimeTracker, 4> a;
        a.emplace_back();
        a.emplace_back();
        po::FixedVector<LifetimeTracker, 4> b(std::move(a));
        REQUIRE(b.size() == 2);
        po::FixedVector<LifetimeTracker, 4> c;
        c.emplace_back();
        c = b;
        REQUIRE(c.size() == 2);
        c = std::move(b);
        a.clear();
    }
    REQUIRE(LifetimeTracker::alive() == 0);
}
