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
    std::byte bytes[ChunkAllocator::CHUNK_SIZE];
};

Entity MakeEntity(u32 i) {
    return Entity::Make(i, 1);
}

// Allocates a row and placement-constructs a Pos{i, -i} into it.
RowSlot AddPosRow(Archetype& a, ComponentId posId, u32 i) {
    const RowSlot s = a.AllocateRow(MakeEntity(i));
    auto* pos = static_cast<Pos*>(a.GetColumn(s.chunk, posId));
    ::new (pos + s.row) Pos{static_cast<float>(i), -static_cast<float>(i)};
    return s;
}

} // namespace

TEST_CASE("Archetype columns respect component alignment", "[ecs][archetype]") {
    ComponentTypes types;
    const ComponentId posId = types.RegisterType<Pos>("Pos");
    const ComponentId bigId = types.RegisterType<Big>("Big");
    ChunkAllocator alloc;
    const ComponentId ids[] = {posId, bigId};
    Archetype a(0, ids, types, alloc);

    const u32 cap = a.CapacityPerChunk();
    REQUIRE(cap >= 1);
    for (u32 i = 0; i < cap + 1; ++i) {
        AddPosRow(a, posId, i + 1);
    }
    REQUIRE(a.ChunkCount() == 2);
    REQUIRE(a.GetRowsInChunk(0) == cap);
    REQUIRE(a.GetRowsInChunk(1) == 1);
    REQUIRE(a.size() == cap + 1);

    for (u32 c = 0; c < 2; ++c) {
        REQUIRE(reinterpret_cast<std::uintptr_t>(a.GetColumn(c, bigId)) % 64 == 0);
        REQUIRE(reinterpret_cast<std::uintptr_t>(a.GetColumn(c, posId)) % alignof(Pos) == 0);
        REQUIRE(reinterpret_cast<std::uintptr_t>(a.GetEntities(c)) % alignof(Entity) == 0);
    }
    REQUIRE(cap * (sizeof(Entity) + sizeof(Pos) + sizeof(Big)) <= 16384);

    // Columns of one chunk must not overlap: entities < Pos < Big, each fully inside the chunk.
    const auto* base = reinterpret_cast<const std::byte*>(a.GetEntities(0));
    const auto* posBegin = static_cast<const std::byte*>(a.GetColumn(0, posId));
    const auto* bigBegin = static_cast<const std::byte*>(a.GetColumn(0, bigId));
    REQUIRE(posBegin >= base + cap * sizeof(Entity));
    REQUIRE(bigBegin >= posBegin + cap * sizeof(Pos));
    REQUIRE(bigBegin + cap * sizeof(Big) <= base + ChunkAllocator::CHUNK_SIZE);
}

TEST_CASE("Archetype removeRow fills hole from last row and frees empty chunk", "[ecs][archetype]") {
    ComponentTypes types;
    const ComponentId posId = types.RegisterType<Pos>("Pos");
    const ComponentId bigId = types.RegisterType<Big>("Big");
    ChunkAllocator alloc;
    const ComponentId ids[] = {posId, bigId};
    Archetype a(0, ids, types, alloc);

    const u32 cap = a.CapacityPerChunk();
    for (u32 i = 0; i < cap + 1; ++i) {
        AddPosRow(a, posId, i + 1);
    }
    const Entity z = MakeEntity(cap + 1);
    REQUIRE(a.ChunkCount() == 2);
    REQUIRE(a.GetEntities(1)[0] == z);
    Pos zPos{};
    std::memcpy(&zPos, a.GetColumn(1, posId), sizeof(Pos));
    REQUIRE(alloc.LiveChunks() == 2);

    const Entity moved = a.RemoveRow(RowSlot{0, 0}, true);
    REQUIRE(moved == z);
    REQUIRE(a.GetEntities(0)[0] == z);
    REQUIRE(std::memcmp(a.GetColumn(0, posId), &zPos, sizeof(Pos)) == 0);
    REQUIRE(a.GetColumnSpan<Pos>(0, posId)[0].x == static_cast<float>(cap + 1));
    REQUIRE(a.ChunkCount() == 1);
    REQUIRE(a.GetRowsInChunk(0) == cap);
    REQUIRE(a.size() == cap);
    REQUIRE(alloc.LiveChunks() == 1);
}

TEST_CASE("Archetype removing the very last row returns null and keeps state", "[ecs][archetype]") {
    ComponentTypes types;
    const ComponentId posId = types.RegisterType<Pos>("Pos");
    ChunkAllocator alloc;
    const ComponentId ids[] = {posId};
    Archetype a(0, ids, types, alloc);

    AddPosRow(a, posId, 1);
    REQUIRE(a.size() == 1);
    const Entity moved = a.RemoveRow(RowSlot{0, 0}, true);
    REQUIRE(moved.IsNull());
    REQUIRE(a.size() == 0);
    REQUIRE(a.ChunkCount() == 0);
    REQUIRE(alloc.LiveChunks() == 0);
}

TEST_CASE("Archetype removeRow destroys exactly the removed row and moves the last row intact",
          "[ecs][archetype]") {
    ComponentTypes types;
    const ComponentId posId = types.RegisterType<Pos>("Pos");
    const ComponentId trackedId = types.RegisterType<Tracked>("Tracked");
    ChunkAllocator alloc;
    const ComponentId ids[] = {posId, trackedId};
    Archetype a(0, ids, types, alloc);

    LifetimeTracker::Reset();
    for (u32 i = 0; i < 3; ++i) {
        const RowSlot s = AddPosRow(a, posId, i + 1);
        auto* t = static_cast<Tracked*>(a.GetColumn(s.chunk, trackedId));
        ::new (t + s.row) Tracked{LifetimeTracker{}, 100 + i};
    }
    LifetimeTracker::Reset();

    Pos lastPos{};
    std::memcpy(&lastPos, a.GetColumnSpan<Pos>(0, posId).data() + 2, sizeof(Pos));

    const Entity moved = a.RemoveRow(RowSlot{0, 0}, true);
    REQUIRE(moved == MakeEntity(3));
    // Removed row destroyed once; last row move-constructed into the hole, then its source destroyed.
    REQUIRE(LifetimeTracker::MoveCount() == 1);
    REQUIRE(LifetimeTracker::DestroyCount() == 2);
    REQUIRE(LifetimeTracker::CopyCount() == 0);
    REQUIRE(a.size() == 2);
    REQUIRE(std::memcmp(a.GetColumnSpan<Pos>(0, posId).data(), &lastPos, sizeof(Pos)) == 0);
    REQUIRE(a.GetColumnSpan<Tracked>(0, trackedId)[0].value == 102);
    REQUIRE(a.GetColumnSpan<Tracked>(0, trackedId)[1].value == 101);
    REQUIRE(a.GetEntities(0)[1] == MakeEntity(2));

    // shouldDestroyComponents=false: the caller already moved the components out, nothing is destroyed
    // for the removed row; the last row is still moved into the hole.
    LifetimeTracker::Reset();
    auto* t0 = a.GetColumnSpan<Tracked>(0, trackedId).data();
    Tracked taken(std::move(*t0));
    t0->~Tracked();
    REQUIRE(LifetimeTracker::MoveCount() == 1);
    REQUIRE(LifetimeTracker::DestroyCount() == 1);
    REQUIRE(a.RemoveRow(RowSlot{0, 0}, false) == MakeEntity(2));
    REQUIRE(LifetimeTracker::MoveCount() == 2);
    REQUIRE(LifetimeTracker::DestroyCount() == 2);
    REQUIRE(a.GetColumnSpan<Tracked>(0, trackedId)[0].value == 101);
    REQUIRE(taken.value == 102);
    REQUIRE(a.size() == 1);
}

TEST_CASE("Archetype destructor destroys remaining rows and returns all chunks", "[ecs][archetype]") {
    ComponentTypes types;
    const ComponentId trackedId = types.RegisterType<Tracked>("Tracked");
    ChunkAllocator alloc;
    u32 rows = 0;
    {
        const ComponentId ids[] = {trackedId};
        Archetype a(0, ids, types, alloc);
        rows = a.CapacityPerChunk() + 5; // spans two chunks
        LifetimeTracker::Reset();
        for (u32 i = 0; i < rows; ++i) {
            const RowSlot s = a.AllocateRow(MakeEntity(i + 1));
            ::new (static_cast<Tracked*>(a.GetColumn(s.chunk, trackedId)) + s.row) Tracked{};
        }
        REQUIRE(a.ChunkCount() == 2);
        REQUIRE(alloc.LiveChunks() == 2);
        REQUIRE(LifetimeTracker::IsAlive() == static_cast<int>(rows));
    }
    REQUIRE(LifetimeTracker::IsAlive() == 0);
    REQUIRE(LifetimeTracker::DestroyCount() == static_cast<int>(rows));
    REQUIRE(alloc.LiveChunks() == 0);
    REQUIRE(alloc.PooledChunks() == 2);
}

TEST_CASE("Archetype exposes ids, mask, column lookup and default edges", "[ecs][archetype]") {
    ComponentTypes types;
    const ComponentId posId = types.RegisterType<Pos>("Pos");
    const ComponentId tagId = types.RegisterType<Tag>("Tag");
    const ComponentId bigId = types.RegisterType<Big>("Big");
    ChunkAllocator alloc;
    const ComponentId ids[] = {posId, tagId};
    Archetype a(7, ids, types, alloc);

    REQUIRE(a.Id() == 7);
    REQUIRE(a.ComponentIds().size() == 2);
    REQUIRE(a.ComponentIds()[0] == posId);
    REQUIRE(a.ComponentIds()[1] == tagId);
    REQUIRE(a.Mask().Test(posId));
    REQUIRE(a.Mask().Test(tagId));
    REQUIRE_FALSE(a.Mask().Test(bigId));
    REQUIRE(a.FindColumnIndex(posId) == 0);
    REQUIRE(a.FindColumnIndex(tagId) == 1);
    REQUIRE(a.FindColumnIndex(bigId) == -1);
    REQUIRE(a.size() == 0);
    REQUIRE(a.ChunkCount() == 0);

    const RowSlot s = a.AllocateRow(MakeEntity(1));
    REQUIRE(s.chunk == 0);
    REQUIRE(s.row == 0);
    REQUIRE(a.GetColumn(0, bigId) == nullptr);
    REQUIRE(a.GetColumnSpan<Big>(0, bigId).empty());
    REQUIRE(a.GetColumn(0, tagId) != nullptr); // empty components still get a (size 1) column
    REQUIRE(a.GetColumnSpan<Pos>(0, posId).size() == 1);

    for (ComponentId c = 0; c < nuts_bolts::ecs::MAX_COMPONENTS; ++c) {
        REQUIRE(a.GetAddEdge(c) == nuts_bolts::ecs::NO_ARCHETYPE);
        REQUIRE(a.GetRemoveEdge(c) == nuts_bolts::ecs::NO_ARCHETYPE);
    }
    a.SetAddEdge(bigId, 3);
    a.SetRemoveEdge(posId, 4);
    REQUIRE(a.GetAddEdge(bigId) == 3);
    REQUIRE(a.GetRemoveEdge(posId) == 4);
    REQUIRE(a.GetAddEdge(posId) == nuts_bolts::ecs::NO_ARCHETYPE);
}

TEST_CASE("Archetype with no table components still stores entities", "[ecs][archetype]") {
    ComponentTypes types;
    ChunkAllocator alloc;
    Archetype a(0, {}, types, alloc);
    REQUIRE(a.CapacityPerChunk() == ChunkAllocator::CHUNK_SIZE / sizeof(Entity));
    const RowSlot s = a.AllocateRow(MakeEntity(9));
    REQUIRE(a.GetEntities(s.chunk)[s.row] == MakeEntity(9));
    REQUIRE(a.RemoveRow(s, true).IsNull());
    REQUIRE(alloc.LiveChunks() == 0);
}

TEST_CASE("Archetype asserts on invalid construction and slots", "[ecs][archetype]") {
    nuts_bolts::test::ScopedThrowingAsserts g;
    ComponentTypes types;
    const ComponentId posId = types.RegisterType<Pos>("Pos");
    const ComponentId hugeId = types.RegisterType<Huge>("Huge");
    const ComponentId stunnedId = types.RegisterType<nuts_bolts::test::Stunned>("Stunned");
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
        AddPosRow(a, posId, 1);
        REQUIRE_THROWS_AS(a.RemoveRow(RowSlot{0, 1}, true), nuts_bolts::test::AssertFailure);
        REQUIRE_THROWS_AS(a.RemoveRow(RowSlot{1, 0}, true), nuts_bolts::test::AssertFailure);
        REQUIRE(a.size() == 1);
    }
    REQUIRE(alloc.LiveChunks() == 0);
}
