#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <utility>

#include "alloc_counter.hpp"
#include "assert_capture.hpp"
#include "core/frame_arena.hpp"
#include "core/pool_allocator.hpp"

TEST_CASE("FrameArena honours alignment and resets", "[core][arena]") {
    nuts_bolts::FrameArena a(1024);
    REQUIRE(a.allocate(3, 1) != nullptr);
    void* p = a.allocate(16, 64);
    REQUIRE(reinterpret_cast<std::uintptr_t>(p) % 64 == 0);
    auto used = a.used();
    a.reset();
    REQUIRE(a.used() == 0);
    REQUIRE(a.highWater() >= used);
}

TEST_CASE("FrameArena overflow asserts", "[core][arena]") {
    nuts_bolts::test::ScopedThrowingAsserts guard;
    nuts_bolts::FrameArena a(64);
    REQUIRE_THROWS(a.allocate(128, 8));
    REQUIRE(a.used() == 0);
    REQUIRE_THROWS(a.allocate(SIZE_MAX - 4, 64));
    REQUIRE(a.used() == 0);
}

TEST_CASE("FrameArena make and makeArray", "[core][arena]") {
    nuts_bolts::FrameArena a(256);
    auto* i = a.make<int>(7);
    REQUIRE(*i == 7);
    auto arr = a.makeArray<int>(4);
    REQUIRE(arr.size() == 4);
    for (int v : arr) REQUIRE(v == 0);
    REQUIRE(a.capacity() == 256);
}

TEST_CASE("FrameArena move leaves the source empty", "[core][arena]") {
    nuts_bolts::FrameArena a(256);
    int* first = a.make<int>(42);
    const std::size_t used = a.used();

    nuts_bolts::FrameArena b(std::move(a));
    REQUIRE(b.capacity() == 256);
    REQUIRE(b.used() == used);
    REQUIRE(*first == 42); // the buffer moved, it was not copied
    REQUIRE(a.capacity() == 0);
    REQUIRE(a.used() == 0);
    REQUIRE(a.highWater() == 0);
    {
        nuts_bolts::test::ScopedThrowingAsserts guard;
        REQUIRE_THROWS(a.allocate(1, 1)); // no longer claims capacity it does not have
    }

    nuts_bolts::FrameArena c(16);
    c = std::move(b);
    REQUIRE(c.capacity() == 256);
    REQUIRE(c.make<int>(1) != nullptr);
    REQUIRE(b.capacity() == 0);
    REQUIRE(b.used() == 0);
}

TEST_CASE("PoolAllocator reuses freed slots without heap traffic", "[core][pool]") {
    nuts_bolts::PoolAllocator<double> pool(2);
    auto* x = pool.create(1.0);
    auto* y = pool.create(2.0);
    REQUIRE(pool.create(3.0) == nullptr);
    nuts_bolts::test::AllocScope scope;
    pool.destroy(x);
    auto* z = pool.create(4.0);
    REQUIRE(z == x);
    REQUIRE(*y == 2.0);
    REQUIRE(scope.countSinceStart() == 0);
}

namespace {
struct Counted {
    static inline int dtors = 0;
    double v = 0;
    ~Counted() { ++dtors; }
};
} // namespace

TEST_CASE("PoolAllocator::destroy validates before destructing", "[core][pool]") {
    nuts_bolts::test::ScopedThrowingAsserts guard;
    nuts_bolts::PoolAllocator<Counted> pool(2);
    Counted* a = pool.create();
    Counted::dtors = 0;

    Counted foreign;
    Counted::dtors = 0;
    REQUIRE_THROWS_AS(pool.destroy(&foreign), nuts_bolts::test::AssertFailure);
    REQUIRE(Counted::dtors == 0);
    REQUIRE(pool.size() == 1);

    auto* misaligned = reinterpret_cast<Counted*>(reinterpret_cast<std::byte*>(a) + 1);
    REQUIRE_THROWS_AS(pool.destroy(misaligned), nuts_bolts::test::AssertFailure);
    REQUIRE(Counted::dtors == 0);
    REQUIRE(pool.size() == 1);

    pool.destroy(a);
    REQUIRE(Counted::dtors == 1);
    REQUIRE(pool.size() == 0);
    Counted::dtors = 0;
}
