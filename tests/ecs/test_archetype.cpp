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

using nuts_bolts::u32;
using nuts_bolts::ecs::Archetype;
using nuts_bolts::ecs::ChunkAllocator;
using nuts_bolts::ecs::ComponentId;
using nuts_bolts::ecs::ComponentTypes;
using nuts_bolts::ecs::Entity;
using nuts_bolts::ecs::RowSlot;
using nuts_bolts::test::Big;
using nuts_bolts::test::LifetimeTracker;
using nuts_bolts::test::Pos;
using nuts_bolts::test::Tag;

namespace {

// Non-trivial component carrying a payload, so moves can be both counted and checked.
struct Tracked {
    LifetimeTracker tracker;
    u32 value = 0;
};

struct Huge {
    std::byte bytes[ChunkAllocator::kChunkSize];
};

Entity makeEntity(u32 i) {
    return Entity::make(i, 1);
}

// Allocates a row and placement-constructs a Pos{i, -i} into it.
RowSlot addPosRow(Archetype& a, ComponentId posId, u32 i) {
    const RowSlot s = a.allocateRow(makeEntity(i));
    auto* pos = static_cast<Pos*>(a.getColumn(s.chunk, posId));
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
    REQUIRE(a.getRowsInChunk(0) == cap);
    REQUIRE(a.getRowsInChunk(1) == 1);
    REQUIRE(a.size() == cap + 1);

    for (u32 c = 0; c < 2; ++c) {
        REQUIRE(reinterpret_cast<std::uintptr_t>(a.getColumn(c, bigId)) % 64 == 0);
        REQUIRE(reinterpret_cast<std::uintptr_t>(a.getColumn(c, posId)) % alignof(Pos) == 0);
        REQUIRE(reinterpret_cast<std::uintptr_t>(a.getEntities(c)) % alignof(Entity) == 0);
    }
    REQUIRE(cap * (sizeof(Entity) + sizeof(Pos) + sizeof(Big)) <= 16384);

    // Columns of one chunk must not overlap: entities < Pos < Big, each fully inside the chunk.
    const auto* base = reinterpret_cast<const std::byte*>(a.getEntities(0));
    const auto* posBegin = static_cast<const std::byte*>(a.getColumn(0, posId));
    const auto* bigBegin = static_cast<const std::byte*>(a.getColumn(0, bigId));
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
    const Entity z = makeEntity(cap + 1);
    REQUIRE(a.chunkCount() == 2);
    REQUIRE(a.getEntities(1)[0] == z);
    Pos zPos{};
    std::memcpy(&zPos, a.getColumn(1, posId), sizeof(Pos));
    REQUIRE(alloc.liveChunks() == 2);

    const Entity moved = a.removeRow(RowSlot{0, 0}, true);
    REQUIRE(moved == z);
    REQUIRE(a.getEntities(0)[0] == z);
    REQUIRE(std::memcmp(a.getColumn(0, posId), &zPos, sizeof(Pos)) == 0);
    REQUIRE(a.getColumnSpan<Pos>(0, posId)[0].x == static_cast<float>(cap + 1));
    REQUIRE(a.chunkCount() == 1);
    REQUIRE(a.getRowsInChunk(0) == cap);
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
        auto* t = static_cast<Tracked*>(a.getColumn(s.chunk, trackedId));
        ::new (t + s.row) Tracked{LifetimeTracker{}, 100 + i};
    }
    LifetimeTracker::reset();

    Pos lastPos{};
    std::memcpy(&lastPos, a.getColumnSpan<Pos>(0, posId).data() + 2, sizeof(Pos));

    const Entity moved = a.removeRow(RowSlot{0, 0}, true);
    REQUIRE(moved == makeEntity(3));
    // Removed row destroyed once; last row move-constructed into the hole, then its source destroyed.
    REQUIRE(LifetimeTracker::moveCount() == 1);
    REQUIRE(LifetimeTracker::destroyCount() == 2);
    REQUIRE(LifetimeTracker::copyCount() == 0);
    REQUIRE(a.size() == 2);
    REQUIRE(std::memcmp(a.getColumnSpan<Pos>(0, posId).data(), &lastPos, sizeof(Pos)) == 0);
    REQUIRE(a.getColumnSpan<Tracked>(0, trackedId)[0].value == 102);
    REQUIRE(a.getColumnSpan<Tracked>(0, trackedId)[1].value == 101);
    REQUIRE(a.getEntities(0)[1] == makeEntity(2));

    // shouldDestroyComponents=false: the caller already moved the components out, nothing is destroyed
    // for the removed row; the last row is still moved into the hole.
    LifetimeTracker::reset();
    auto* t0 = a.getColumnSpan<Tracked>(0, trackedId).data();
    Tracked taken(std::move(*t0));
    t0->~Tracked();
    REQUIRE(LifetimeTracker::moveCount() == 1);
    REQUIRE(LifetimeTracker::destroyCount() == 1);
    REQUIRE(a.removeRow(RowSlot{0, 0}, false) == makeEntity(2));
    REQUIRE(LifetimeTracker::moveCount() == 2);
    REQUIRE(LifetimeTracker::destroyCount() == 2);
    REQUIRE(a.getColumnSpan<Tracked>(0, trackedId)[0].value == 101);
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
            const RowSlot s = a.allocateRow(makeEntity(i + 1));
            ::new (static_cast<Tracked*>(a.getColumn(s.chunk, trackedId)) + s.row) Tracked{};
        }
        REQUIRE(a.chunkCount() == 2);
        REQUIRE(alloc.liveChunks() == 2);
        REQUIRE(LifetimeTracker::isAlive() == static_cast<int>(rows));
    }
    REQUIRE(LifetimeTracker::isAlive() == 0);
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
    REQUIRE(a.findColumnIndex(posId) == 0);
    REQUIRE(a.findColumnIndex(tagId) == 1);
    REQUIRE(a.findColumnIndex(bigId) == -1);
    REQUIRE(a.size() == 0);
    REQUIRE(a.chunkCount() == 0);

    const RowSlot s = a.allocateRow(makeEntity(1));
    REQUIRE(s.chunk == 0);
    REQUIRE(s.row == 0);
    REQUIRE(a.getColumn(0, bigId) == nullptr);
    REQUIRE(a.getColumnSpan<Big>(0, bigId).empty());
    REQUIRE(a.getColumn(0, tagId) != nullptr); // empty components still get a (size 1) column
    REQUIRE(a.getColumnSpan<Pos>(0, posId).size() == 1);

    for (ComponentId c = 0; c < nuts_bolts::ecs::kMaxComponents; ++c) {
        REQUIRE(a.getAddEdge(c) == nuts_bolts::ecs::kNoArchetype);
        REQUIRE(a.getRemoveEdge(c) == nuts_bolts::ecs::kNoArchetype);
    }
    a.setAddEdge(bigId, 3);
    a.setRemoveEdge(posId, 4);
    REQUIRE(a.getAddEdge(bigId) == 3);
    REQUIRE(a.getRemoveEdge(posId) == 4);
    REQUIRE(a.getAddEdge(posId) == nuts_bolts::ecs::kNoArchetype);
}

TEST_CASE("Archetype with no table components still stores entities", "[ecs][archetype]") {
    ComponentTypes types;
    ChunkAllocator alloc;
    Archetype a(0, {}, types, alloc);
    REQUIRE(a.capacityPerChunk() == ChunkAllocator::kChunkSize / sizeof(Entity));
    const RowSlot s = a.allocateRow(makeEntity(9));
    REQUIRE(a.getEntities(s.chunk)[s.row] == makeEntity(9));
    REQUIRE(a.removeRow(s, true).isNull());
    REQUIRE(alloc.liveChunks() == 0);
}

TEST_CASE("Archetype asserts on invalid construction and slots", "[ecs][archetype]") {
    nuts_bolts::test::ScopedThrowingAsserts g;
    ComponentTypes types;
    const ComponentId posId = types.registerType<Pos>("Pos");
    const ComponentId hugeId = types.registerType<Huge>("Huge");
    const ComponentId stunnedId = types.registerType<nuts_bolts::test::Stunned>("Stunned");
    ChunkAllocator alloc;

    SECTION("a row that cannot fit in one chunk") {
        const ComponentId ids[] = {hugeId};
        REQUIRE_THROWS_AS(Archetype(0, ids, types, alloc), nuts_bolts::test::AssertFailure);
    }
    SECTION("unsorted ids") {
        const ComponentId ids[] = {hugeId, posId};
        REQUIRE_THROWS_AS(Archetype(0, ids, types, alloc), nuts_bolts::test::AssertFailure);
    }
    SECTION("sparse component") {
        const ComponentId ids[] = {posId, stunnedId};
        REQUIRE_THROWS_AS(Archetype(0, ids, types, alloc), nuts_bolts::test::AssertFailure);
    }
    SECTION("removing an out-of-range slot") {
        const ComponentId ids[] = {posId};
        Archetype a(0, ids, types, alloc);
        addPosRow(a, posId, 1);
        REQUIRE_THROWS_AS(a.removeRow(RowSlot{0, 1}, true), nuts_bolts::test::AssertFailure);
        REQUIRE_THROWS_AS(a.removeRow(RowSlot{1, 0}, true), nuts_bolts::test::AssertFailure);
        REQUIRE(a.size() == 1);
    }
    REQUIRE(alloc.liveChunks() == 0);
}
