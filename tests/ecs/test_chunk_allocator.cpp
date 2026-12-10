#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <set>
#include <utility>
#include <vector>

#include "alloc_counter.hpp"
#include "assert_capture.hpp"
#include "ecs/chunk_allocator.hpp"

TEST_CASE("ChunkAllocator recycles chunks", "[ecs][chunk]") {
    po::ecs::ChunkAllocator ca;
    auto* a = ca.acquire();
    REQUIRE(reinterpret_cast<std::uintptr_t>(a) % 64 == 0);
    ca.release(a);
    REQUIRE(ca.liveChunks() == 0);
    REQUIRE(ca.pooledChunks() == 1);
    po::test::AllocScope s;
    REQUIRE(ca.acquire() == a);
    REQUIRE(s.count() == 0);
}

TEST_CASE("ChunkAllocator hands out distinct writable aligned chunks", "[ecs][chunk]") {
    po::ecs::ChunkAllocator ca;
    std::vector<std::byte*> chunks;
    std::set<std::byte*> unique;
    for (int i = 0; i < 8; ++i) {
        auto* c = ca.acquire();
        REQUIRE(reinterpret_cast<std::uintptr_t>(c) % po::ecs::ChunkAllocator::kChunkAlign == 0);
        c[0] = std::byte{1};
        c[po::ecs::ChunkAllocator::kChunkSize - 1] = std::byte{2};
        chunks.push_back(c);
        unique.insert(c);
    }
    REQUIRE(unique.size() == 8);
    REQUIRE(ca.liveChunks() == 8);
    for (auto* c : chunks) {
        ca.release(c);
    }
    REQUIRE(ca.liveChunks() == 0);
    REQUIRE(ca.pooledChunks() == 8);
}

TEST_CASE("ChunkAllocator release does not allocate", "[ecs][chunk]") {
    po::ecs::ChunkAllocator ca;
    std::vector<std::byte*> chunks;
    for (int i = 0; i < 5; ++i) {
        chunks.push_back(ca.acquire());
    }
    po::test::AllocScope s;
    for (auto* c : chunks) {
        ca.release(c);
    }
    REQUIRE(s.count() == 0);
}

TEST_CASE("ChunkAllocator rejects invalid release", "[ecs][chunk]") {
    po::test::ScopedThrowingAsserts g;
    po::ecs::ChunkAllocator ca;
    po::ecs::ChunkAllocator other;
    auto* a = ca.acquire();
    auto* foreign = other.acquire();

    REQUIRE_THROWS_AS(ca.release(nullptr), po::test::AssertFailure);
    REQUIRE_THROWS_AS(ca.release(foreign), po::test::AssertFailure);
    REQUIRE(ca.liveChunks() == 1);
    REQUIRE(ca.pooledChunks() == 0);

    ca.release(a);
    REQUIRE_THROWS_AS(ca.release(a), po::test::AssertFailure);
    REQUIRE(ca.pooledChunks() == 1);
}

TEST_CASE("ChunkAllocator move leaves the source empty", "[ecs][chunk]") {
    po::ecs::ChunkAllocator src;
    auto* a = src.acquire();
    auto* b = src.acquire();
    src.release(b);

    po::ecs::ChunkAllocator dst(std::move(src));
    REQUIRE(src.liveChunks() == 0);
    REQUIRE(src.pooledChunks() == 0);
    REQUIRE(dst.liveChunks() == 1);
    REQUIRE(dst.pooledChunks() == 1);
    REQUIRE(dst.acquire() == b);
    dst.release(a);

    po::ecs::ChunkAllocator assigned;
    assigned.acquire();
    assigned = std::move(dst);
    REQUIRE(dst.liveChunks() == 0);
    REQUIRE(dst.pooledChunks() == 0);
    REQUIRE(assigned.liveChunks() == 1);
    REQUIRE(assigned.pooledChunks() == 1);
}
