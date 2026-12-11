#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <set>
#include <utility>
#include <vector>

#include "alloc_counter.hpp"
#include "assert_capture.hpp"
#include "ecs/chunk_allocator.hpp"

TEST_CASE("ChunkAllocator recycles chunks", "[ecs][chunk]") {
    prosthetic::ecs::ChunkAllocator ca;
    auto* a = ca.acquire();
    REQUIRE(reinterpret_cast<std::uintptr_t>(a) % 64 == 0);
    ca.release(a);
    REQUIRE(ca.liveChunks() == 0);
    REQUIRE(ca.pooledChunks() == 1);
    prosthetic::test::AllocScope s;
    REQUIRE(ca.acquire() == a);
    REQUIRE(s.count() == 0);
}

TEST_CASE("ChunkAllocator hands out distinct writable aligned chunks", "[ecs][chunk]") {
    prosthetic::ecs::ChunkAllocator ca;
    std::vector<std::byte*> chunks;
    std::set<std::byte*> unique;
    for (int i = 0; i < 8; ++i) {
        auto* c = ca.acquire();
        REQUIRE(reinterpret_cast<std::uintptr_t>(c) % prosthetic::ecs::ChunkAllocator::kChunkAlign == 0);
        c[0] = std::byte{1};
        c[prosthetic::ecs::ChunkAllocator::kChunkSize - 1] = std::byte{2};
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
    prosthetic::ecs::ChunkAllocator ca;
    std::vector<std::byte*> chunks;
    for (int i = 0; i < 5; ++i) {
        chunks.push_back(ca.acquire());
    }
    prosthetic::test::AllocScope s;
    for (auto* c : chunks) {
        ca.release(c);
    }
    REQUIRE(s.count() == 0);
}

TEST_CASE("ChunkAllocator rejects invalid release", "[ecs][chunk]") {
    prosthetic::test::ScopedThrowingAsserts g;
    prosthetic::ecs::ChunkAllocator ca;
    prosthetic::ecs::ChunkAllocator other;
    auto* a = ca.acquire();
    auto* foreign = other.acquire();

    REQUIRE_THROWS_AS(ca.release(nullptr), prosthetic::test::AssertFailure);
    REQUIRE_THROWS_AS(ca.release(foreign), prosthetic::test::AssertFailure);
    REQUIRE(ca.liveChunks() == 1);
    REQUIRE(ca.pooledChunks() == 0);

    ca.release(a);
    REQUIRE_THROWS_AS(ca.release(a), prosthetic::test::AssertFailure);
    REQUIRE(ca.pooledChunks() == 1);
}

TEST_CASE("ChunkAllocator move leaves the source empty", "[ecs][chunk]") {
    prosthetic::ecs::ChunkAllocator src;
    auto* a = src.acquire();
    auto* b = src.acquire();
    src.release(b);

    prosthetic::ecs::ChunkAllocator dst(std::move(src));
    REQUIRE(src.liveChunks() == 0);
    REQUIRE(src.pooledChunks() == 0);
    REQUIRE(dst.liveChunks() == 1);
    REQUIRE(dst.pooledChunks() == 1);
    REQUIRE(dst.acquire() == b);
    dst.release(a);

    prosthetic::ecs::ChunkAllocator assigned;
    assigned.acquire();
    assigned = std::move(dst);
    REQUIRE(dst.liveChunks() == 0);
    REQUIRE(dst.pooledChunks() == 0);
    REQUIRE(assigned.liveChunks() == 1);
    REQUIRE(assigned.pooledChunks() == 1);
}
