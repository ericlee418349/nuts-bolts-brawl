#include <catch2/catch_test_macros.hpp>
#include <new>

#include "alloc_counter.hpp"
#include "core/ring_buffer.hpp"

TEST_CASE("RingBuffer overwrites oldest when full", "[core][ring]") {
    nuts_bolts::RingBuffer<int, 4> r;
    for (int i = 0; i < 6; ++i) r.Push(i);
    REQUIRE(r.size() == 4);
    REQUIRE(r.IsFull());
    REQUIRE(r[0] == 2);
    REQUIRE(r[3] == 5);
    REQUIRE(r.back() == 5);
}

TEST_CASE("RingBuffer clear resets", "[core][ring]") {
    nuts_bolts::RingBuffer<int, 4> r;
    r.Push(1);
    r.Push(2);
    r.Clear();
    REQUIRE(r.size() == 0);
    REQUIRE_FALSE(r.IsFull());
    r.Push(7);
    REQUIRE(r[0] == 7);
    REQUIRE(r.back() == 7);
}

TEST_CASE("RingBuffer push never allocates", "[core][ring][alloc]") {
    nuts_bolts::RingBuffer<int, 1024> r;
    nuts_bolts::test::AllocScope scope;
    for (int i = 0; i < 5000; ++i) r.Push(i);
    const auto n = scope.CountSinceStart();
    REQUIRE(n == 0);
}

namespace {
void* volatile gSink = nullptr; // defeats allocation elision
}

TEST_CASE("AllocScope counts new/delete forms", "[core][alloc]") {
    nuts_bolts::test::AllocScope scope;
    int* a = new int(1);
    int* b = new int[4];
    int* c = new (std::nothrow) int(2);
    struct alignas(64) Big {
        char d[64];
    };
    Big* d = new Big;
    gSink = a;
    gSink = b;
    gSink = c;
    gSink = d;
    delete a;
    delete[] b;
    delete c;
    delete d;
    const auto n = scope.CountSinceStart();
    REQUIRE(n == 4);
}
