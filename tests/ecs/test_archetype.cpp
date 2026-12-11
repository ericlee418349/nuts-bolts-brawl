#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <new>
#include <vector>

#include "assert_capture.hpp"
#include "ecs/archetype.hpp"
#include "ecs/chunk_allocator.hpp"
#include "ecs/component.hpp"
#include "ecs/entity.hpp"
#include "lifetime_tracker.hpp"
#include "test_components.hpp"

using prosthetic::u32;
using prosthetic::ecs::Archetype;
using prosthetic::ecs::ChunkAllocator;
using prosthetic::ecs::ComponentId;
using prosthetic::ecs::ComponentTypes;
using prosthetic::ecs::Entity;
using prosthetic::ecs::RowSlot;
using prosthetic::test::Big;
using prosthetic::test::LifetimeTracker;
using prosthetic::test::Pos;
using prosthetic::test::Tag;

namespace {

// Non-trivial component carrying a payload, so moves can be both counted and checked.
struct Tracked {
    LifetimeTracker tracker;
    u32 value = 0;
};

struct Huge {
    std::byte bytes[ChunkAllocator::kChunkSize];
};

Entity entityFor(u32 i) {
    return Entity::make(i, 1);
}

// Allocates a row and placement-constructs a Pos{i, -i} into it.
RowSlot addPosRow(Archetype& a, ComponentId posId, u32 i) {
    const RowSlot s = a.allocateRow(entityFor(i));
    auto* pos = static_cast<Pos*>(a.column(s.chunk, posId));
    ::new (pos + s.row) Pos{static_cast<float>(i), -static_cast<float>(i)};
    return s;
}

} // namespace

TEST_CASE("Archetype columns respect component alignment", "[ecs][archetype]") {
    ComponentTypes types;
    const ComponentId posId = types.registerType<Pos>("Pos");
    const ComponentId bigId = types.registerType<Big>("Big");
    ChunkAllocator alloc;
    const ComponentId ids[] = {posId, bigId};
    Archetype a(0, ids, types, alloc);

    const u32 cap = a.capacityPerChunk();
    REQUIRE(cap >= 1);
    for (u32 i = 0; i < cap + 1; ++i) {
        addPosRow(a, posId, i + 1);
    }
    REQUIRE(a.chunkCount() == 2);
    REQUIRE(a.rowsInChunk(0) == cap);
    REQUIRE(a.rowsInChunk(1) == 1);
    REQUIRE(a.size() == cap + 1);

    for (u32 c = 0; c < 2; ++c) {
        REQUIRE(reinterpret_cast<std::uintptr_t>(a.column(c, bigId)) % 64 == 0);
        REQUIRE(reinterpret_cast<std::uintptr_t>(a.column(c, posId)) % alignof(Pos) == 0);
        REQUIRE(reinterpret_cast<std::uintptr_t>(a.entities(c)) % alignof(Entity) == 0);
    }
    REQUIRE(cap * (sizeof(Entity) + sizeof(Pos) + sizeof(Big)) <= 16384);

    // Columns of one chunk must not overlap: entities < Pos < Big, each fully inside the chunk.
    const auto* base = reinterpret_cast<const std::byte*>(a.entities(0));
    const auto* posBegin = static_cast<const std::byte*>(a.column(0, posId));
    const auto* bigBegin = static_cast<const std::byte*>(a.column(0, bigId));
    REQUIRE(posBegin >= base + cap * sizeof(Entity));
    REQUIRE(bigBegin >= posBegin + cap * sizeof(Pos));
    REQUIRE(bigBegin + cap * sizeof(Big) <= base + ChunkAllocator::kChunkSize);
}

TEST_CASE("Archetype removeRow fills hole from last row and frees empty chunk", "[ecs][archetype]") {
    ComponentTypes types;
    const ComponentId posId = types.registerType<Pos>("Pos");
    const ComponentId bigId = types.registerType<Big>("Big");
    ChunkAllocator alloc;
    const ComponentId ids[] = {posId, bigId};
    Archetype a(0, ids, types, alloc);

    const u32 cap = a.capacityPerChunk();
    for (u32 i = 0; i < cap + 1; ++i) {
        addPosRow(a, posId, i + 1);
    }
    const Entity z = entityFor(cap + 1);
    REQUIRE(a.chunkCount() == 2);
    REQUIRE(a.entities(1)[0] == z);
    Pos zPos{};
    std::memcpy(&zPos, a.column(1, posId), sizeof(Pos));
    REQUIRE(alloc.liveChunks() == 2);

    const Entity moved = a.removeRow(RowSlot{0, 0}, true);
    REQUIRE(moved == z);
    REQUIRE(a.entities(0)[0] == z);
    REQUIRE(std::memcmp(a.column(0, posId), &zPos, sizeof(Pos)) == 0);
    REQUIRE(a.span<Pos>(0, posId)[0].x == static_cast<float>(cap + 1));
    REQUIRE(a.chunkCount() == 1);
    REQUIRE(a.rowsInChunk(0) == cap);
    REQUIRE(a.size() == cap);
    REQUIRE(alloc.liveChunks() == 1);
}

TEST_CASE("Archetype removing the very last row returns null and keeps state", "[ecs][archetype]") {
    ComponentTypes types;
    const ComponentId posId = types.registerType<Pos>("Pos");
    ChunkAllocator alloc;
    const ComponentId ids[] = {posId};
    Archetype a(0, ids, types, alloc);

    addPosRow(a, posId, 1);
    REQUIRE(a.size() == 1);
    const Entity moved = a.removeRow(RowSlot{0, 0}, true);
    REQUIRE(moved.isNull());
    REQUIRE(a.size() == 0);
    REQUIRE(a.chunkCount() == 0);
    REQUIRE(alloc.liveChunks() == 0);
}

TEST_CASE("Archetype removeRow destroys exactly the removed row and moves the last row intact",
          "[ecs][archetype]") {
    ComponentTypes types;
    const ComponentId posId = types.registerType<Pos>("Pos");
    const ComponentId trackedId = types.registerType<Tracked>("Tracked");
    ChunkAllocator alloc;
    const ComponentId ids[] = {posId, trackedId};
    Archetype a(0, ids, types, alloc);

    LifetimeTracker::reset();
    for (u32 i = 0; i < 3; ++i) {
        const RowSlot s = addPosRow(a, posId, i + 1);
        auto* t = static_cast<Tracked*>(a.column(s.chunk, trackedId));
        ::new (t + s.row) Tracked{LifetimeTracker{}, 100 + i};
    }
    LifetimeTracker::reset();

    Pos lastPos{};
    std::memcpy(&lastPos, a.span<Pos>(0, posId).data() + 2, sizeof(Pos));

    const Entity moved = a.removeRow(RowSlot{0, 0}, true);
    REQUIRE(moved == entityFor(3));
    // Removed row destroyed once; last row move-constructed into the hole, then its source destroyed.
    REQUIRE(LifetimeTracker::moveCount() == 1);
    REQUIRE(LifetimeTracker::destroyCount() == 2);
    REQUIRE(LifetimeTracker::copyCount() == 0);
    REQUIRE(a.size() == 2);
    REQUIRE(std::memcmp(a.span<Pos>(0, posId).data(), &lastPos, sizeof(Pos)) == 0);
    REQUIRE(a.span<Tracked>(0, trackedId)[0].value == 102);
    REQUIRE(a.span<Tracked>(0, trackedId)[1].value == 101);
    REQUIRE(a.entities(0)[1] == entityFor(2));

    // destroyComponents=false: the caller already moved the components out, nothing is destroyed
    // for the removed row; the last row is still moved into the hole.
    LifetimeTracker::reset();
    auto* t0 = a.span<Tracked>(0, trackedId).data();
    Tracked taken(std::move(*t0));
    t0->~Tracked();
    REQUIRE(LifetimeTracker::moveCount() == 1);
    REQUIRE(LifetimeTracker::destroyCount() == 1);
    REQUIRE(a.removeRow(RowSlot{0, 0}, false) == entityFor(2));
    REQUIRE(LifetimeTracker::moveCount() == 2);
    REQUIRE(LifetimeTracker::destroyCount() == 2);
    REQUIRE(a.span<Tracked>(0, trackedId)[0].value == 101);
    REQUIRE(taken.value == 102);
    REQUIRE(a.size() == 1);
}

TEST_CASE("Archetype destructor destroys remaining rows and returns all chunks", "[ecs][archetype]") {
    ComponentTypes types;
    const ComponentId trackedId = types.registerType<Tracked>("Tracked");
    ChunkAllocator alloc;
    u32 rows = 0;
    {
        const ComponentId ids[] = {trackedId};
        Archetype a(0, ids, types, alloc);
        rows = a.capacityPerChunk() + 5; // spans two chunks
        LifetimeTracker::reset();
        for (u32 i = 0; i < rows; ++i) {
            const RowSlot s = a.allocateRow(entityFor(i + 1));
            ::new (static_cast<Tracked*>(a.column(s.chunk, trackedId)) + s.row) Tracked{};
        }
        REQUIRE(a.chunkCount() == 2);
        REQUIRE(alloc.liveChunks() == 2);
        REQUIRE(LifetimeTracker::alive() == static_cast<int>(rows));
    }
    REQUIRE(LifetimeTracker::alive() == 0);
    REQUIRE(LifetimeTracker::destroyCount() == static_cast<int>(rows));
    REQUIRE(alloc.liveChunks() == 0);
    REQUIRE(alloc.pooledChunks() == 2);
}

TEST_CASE("Archetype exposes ids, mask, column lookup and default edges", "[ecs][archetype]") {
    ComponentTypes types;
    const ComponentId posId = types.registerType<Pos>("Pos");
    const ComponentId tagId = types.registerType<Tag>("Tag");
    const ComponentId bigId = types.registerType<Big>("Big");
    ChunkAllocator alloc;
    const ComponentId ids[] = {posId, tagId};
    Archetype a(7, ids, types, alloc);

    REQUIRE(a.id() == 7);
    REQUIRE(a.componentIds().size() == 2);
    REQUIRE(a.componentIds()[0] == posId);
    REQUIRE(a.componentIds()[1] == tagId);
    REQUIRE(a.mask().test(posId));
    REQUIRE(a.mask().test(tagId));
    REQUIRE_FALSE(a.mask().test(bigId));
    REQUIRE(a.columnIndex(posId) == 0);
    REQUIRE(a.columnIndex(tagId) == 1);
    REQUIRE(a.columnIndex(bigId) == -1);
    REQUIRE(a.size() == 0);
    REQUIRE(a.chunkCount() == 0);

    const RowSlot s = a.allocateRow(entityFor(1));
    REQUIRE(s.chunk == 0);
    REQUIRE(s.row == 0);
    REQUIRE(a.column(0, bigId) == nullptr);
    REQUIRE(a.span<Big>(0, bigId).empty());
    REQUIRE(a.column(0, tagId) != nullptr); // empty components still get a (size 1) column
    REQUIRE(a.span<Pos>(0, posId).size() == 1);

    for (ComponentId c = 0; c < prosthetic::ecs::kMaxComponents; ++c) {
        REQUIRE(a.addEdge(c) == prosthetic::ecs::kNoArchetype);
        REQUIRE(a.removeEdge(c) == prosthetic::ecs::kNoArchetype);
    }
    a.setAddEdge(bigId, 3);
    a.setRemoveEdge(posId, 4);
    REQUIRE(a.addEdge(bigId) == 3);
    REQUIRE(a.removeEdge(posId) == 4);
    REQUIRE(a.addEdge(posId) == prosthetic::ecs::kNoArchetype);
}

TEST_CASE("Archetype with no table components still stores entities", "[ecs][archetype]") {
    ComponentTypes types;
    ChunkAllocator alloc;
    Archetype a(0, {}, types, alloc);
    REQUIRE(a.capacityPerChunk() == ChunkAllocator::kChunkSize / sizeof(Entity));
    const RowSlot s = a.allocateRow(entityFor(9));
    REQUIRE(a.entities(s.chunk)[s.row] == entityFor(9));
    REQUIRE(a.removeRow(s, true).isNull());
    REQUIRE(alloc.liveChunks() == 0);
}

TEST_CASE("Archetype asserts on invalid construction and slots", "[ecs][archetype]") {
    prosthetic::test::ScopedThrowingAsserts g;
    ComponentTypes types;
    const ComponentId posId = types.registerType<Pos>("Pos");
    const ComponentId hugeId = types.registerType<Huge>("Huge");
    const ComponentId stunnedId = types.registerType<prosthetic::test::Stunned>("Stunned");
    ChunkAllocator alloc;

    SECTION("a row that cannot fit in one chunk") {
        const ComponentId ids[] = {hugeId};
        REQUIRE_THROWS_AS(Archetype(0, ids, types, alloc), prosthetic::test::AssertFailure);
    }
    SECTION("unsorted ids") {
        const ComponentId ids[] = {hugeId, posId};
        REQUIRE_THROWS_AS(Archetype(0, ids, types, alloc), prosthetic::test::AssertFailure);
    }
    SECTION("sparse component") {
        const ComponentId ids[] = {posId, stunnedId};
        REQUIRE_THROWS_AS(Archetype(0, ids, types, alloc), prosthetic::test::AssertFailure);
    }
    SECTION("removing an out-of-range slot") {
        const ComponentId ids[] = {posId};
        Archetype a(0, ids, types, alloc);
        addPosRow(a, posId, 1);
        REQUIRE_THROWS_AS(a.removeRow(RowSlot{0, 1}, true), prosthetic::test::AssertFailure);
        REQUIRE_THROWS_AS(a.removeRow(RowSlot{1, 0}, true), prosthetic::test::AssertFailure);
        REQUIRE(a.size() == 1);
    }
    REQUIRE(alloc.liveChunks() == 0);
}
