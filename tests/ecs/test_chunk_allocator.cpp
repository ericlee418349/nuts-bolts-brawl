#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <set>
#include <utility>
#include <vector>

#include "alloc_counter.hpp"
#include "assert_capture.hpp"
#include "ecs/chunk_allocator.hpp"

TEST_CASE("ChunkAllocator recycles chunks", "[ecs][chunk]") {
    nuts_bolts::ecs::ChunkAllocator ca;
    auto* a = ca.Acquire();
    REQUIRE(reinterpret_cast<std::uintptr_t>(a) % 64 == 0);
    ca.Release(a);
    REQUIRE(ca.LiveChunks() == 0);
    REQUIRE(ca.PooledChunks() == 1);
    nuts_bolts::test::AllocScope s;
    REQUIRE(ca.Acquire() == a);
    REQUIRE(s.CountSinceStart() == 0);
}

TEST_CASE("ChunkAllocator hands out distinct writable aligned chunks", "[ecs][chunk]") {
    nuts_bolts::ecs::ChunkAllocator ca;
    std::vector<std::byte*> chunks;
    std::set<std::byte*> unique;
    for (int i = 0; i < 8; ++i) {
        auto* c = ca.Acquire();
        REQUIRE(reinterpret_cast<std::uintptr_t>(c) % nuts_bolts::ecs::ChunkAllocator::CHUNK_ALIGN == 0);
        c[0] = std::byte{1};
        c[nuts_bolts::ecs::ChunkAllocator::CHUNK_SIZE - 1] = std::byte{2};
        chunks.push_back(c);
        unique.insert(c);
    }
    REQUIRE(unique.size() == 8);
    REQUIRE(ca.LiveChunks() == 8);
    for (auto* c : chunks) {
        ca.Release(c);
    }
    REQUIRE(ca.LiveChunks() == 0);
    REQUIRE(ca.PooledChunks() == 8);
}

TEST_CASE("ChunkAllocator release does not allocate", "[ecs][chunk]") {
    nuts_bolts::ecs::ChunkAllocator ca;
    std::vector<std::byte*> chunks;
    for (int i = 0; i < 5; ++i) {
        chunks.push_back(ca.Acquire());
    }
    nuts_bolts::test::AllocScope s;
    for (auto* c : chunks) {
        ca.Release(c);
    }
    REQUIRE(s.CountSinceStart() == 0);
}

TEST_CASE("ChunkAllocator rejects invalid release", "[ecs][chunk]") {
    nuts_bolts::test::ScopedThrowingAsserts g;
    nuts_bolts::ecs::ChunkAllocator ca;
    nuts_bolts::ecs::ChunkAllocator other;
    auto* a = ca.Acquire();
    auto* foreign = other.Acquire();

    REQUIRE_THROWS_AS(ca.Release(nullptr), nuts_bolts::test::AssertFailure);
    REQUIRE_THROWS_AS(ca.Release(foreign), nuts_bolts::test::AssertFailure);
    REQUIRE(ca.LiveChunks() == 1);
    REQUIRE(ca.PooledChunks() == 0);

    ca.Release(a);
    REQUIRE_THROWS_AS(ca.Release(a), nuts_bolts::test::AssertFailure);
    REQUIRE(ca.PooledChunks() == 1);
}

TEST_CASE("ChunkAllocator move leaves the source empty", "[ecs][chunk]") {
    nuts_bolts::ecs::ChunkAllocator src;
    auto* a = src.Acquire();
    auto* b = src.Acquire();
    src.Release(b);

    nuts_bolts::ecs::ChunkAllocator dst(std::move(src));
    REQUIRE(src.LiveChunks() == 0);
    REQUIRE(src.PooledChunks() == 0);
    REQUIRE(dst.LiveChunks() == 1);
    REQUIRE(dst.PooledChunks() == 1);
    REQUIRE(dst.Acquire() == b);
    dst.Release(a);

    nuts_bolts::ecs::ChunkAllocator assigned;
    assigned.Acquire();
    assigned = std::move(dst);
    REQUIRE(dst.LiveChunks() == 0);
    REQUIRE(dst.PooledChunks() == 0);
    REQUIRE(assigned.LiveChunks() == 1);
    REQUIRE(assigned.PooledChunks() == 1);
}
