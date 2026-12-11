#include <catch2/catch_test_macros.hpp>
#include <new>

#include "alloc_counter.hpp"
#include "core/ring_buffer.hpp"

TEST_CASE("RingBuffer overwrites oldest when full", "[core][ring]") {
    prosthetic::RingBuffer<int, 4> r;
    for (int i = 0; i < 6; ++i) r.push(i);
    REQUIRE(r.size() == 4);
    REQUIRE(r.full());
    REQUIRE(r[0] == 2);
    REQUIRE(r[3] == 5);
    REQUIRE(r.back() == 5);
}

TEST_CASE("RingBuffer clear resets", "[core][ring]") {
    prosthetic::RingBuffer<int, 4> r;
    r.push(1);
    r.push(2);
    r.clear();
    REQUIRE(r.size() == 0);
    REQUIRE_FALSE(r.full());
    r.push(7);
    REQUIRE(r[0] == 7);
    REQUIRE(r.back() == 7);
}

TEST_CASE("RingBuffer push never allocates", "[core][ring][alloc]") {
    prosthetic::RingBuffer<int, 1024> r;
    prosthetic::test::AllocScope scope;
    for (int i = 0; i < 5000; ++i) r.push(i);
    const auto n = scope.count();
    REQUIRE(n == 0);
}

namespace {
void* volatile g_sink = nullptr; // defeats allocation elision
}

TEST_CASE("AllocScope counts new/delete forms", "[core][alloc]") {
    prosthetic::test::AllocScope scope;
    int* a = new int(1);
    int* b = new int[4];
    int* c = new (std::nothrow) int(2);
    struct alignas(64) Big {
        char d[64];
    };
    Big* d = new Big;
    g_sink = a;
    g_sink = b;
    g_sink = c;
    g_sink = d;
    delete a;
    delete[] b;
    delete c;
    delete d;
    const auto n = scope.count();
    REQUIRE(n == 4);
}
