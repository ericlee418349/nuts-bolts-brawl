#pragma once

#include <array>
#include <map>
#include <memory>
#include <vector>

#include "core/types.hpp"
#include "ecs/archetype.hpp"
#include "ecs/chunk_allocator.hpp"
#include "ecs/command_buffer.hpp"
#include "ecs/component.hpp"
#include "ecs/entity.hpp"
#include "ecs/query.hpp"
#include "ecs/sparse_set.hpp"

namespace nuts_bolts::ecs {

// Where a live entity's Table components are stored. Indexed by entity index.
// archetype is NO_ARCHETYPE while the index is free; chunk then holds the next index of the
// intrusive FIFO free list (NO_FREE_INDEX at the tail), so recycling never allocates.
struct EntityRecord {
    u32 archetype;
    u32 chunk;
    u32 row;
    u32 generation;
};

// Owns all entities and components of one simulation.
//
// Table components live in archetypes (one per distinct set of Table component ids);
// adding or removing one migrates the entity along a cached add/remove edge.
// Sparse components live in a SparseSet<T> per type and never change the archetype.
// The empty archetype (no Table components) always has id 0.
class World {
public:
    World();
    ~World();

    World(const World&) = delete;
    World& operator=(const World&) = delete;

    template <class T>
    ComponentId RegisterComponent(const char* name);

    // Creates an entity in the empty archetype.
    Entity Spawn();
    // Creates an entity directly in the archetype for the Table components among Ts,
    // and stores the Sparse ones in their sparse sets. If resolving an id asserts (with a
    // throwing handler) or a copy/allocation throws, no entity is created and no component is
    // leaked. Observable leftovers: a newly created (empty) archetype may remain, and an entity
    // index that was taken goes back to the end of the free list with a bumped generation.
    template <class... Ts>
    Entity SpawnWith(Ts&&... comps);

    // Destroys Table components, removes e from every sparse storage, bumps the
    // generation and queues the index for reuse (FIFO).
    void Destroy(Entity e);
    [[nodiscard]] bool IsAlive(Entity e) const;

    // Constructs T from args; overwrites the value if e already has a T.
    template <class T, class... A>
    T& Add(Entity e, A&&... args);
    // Does nothing if e has no T.
    template <class T>
    void Remove(Entity e);
    // nullptr if e is not alive or has no T.
    template <class T>
    [[nodiscard]] T* Get(Entity e);
    template <class T>
    [[nodiscard]] bool Has(Entity e) const;

    u32 EntityCount() const { return _aliveCount; }
    // Entity slots ever handed out (live, dead and free): grows only past the high-water mark.
    u32 EntitySlotCount() const { return static_cast<u32>(_records.size()); }
    u32 ArchetypeCount() const { return static_cast<u32>(_archetypes.size()); }
    const Archetype& GetArchetype(u32 id) const;
    // Archetype id of a live entity, NO_ARCHETYPE if e is not alive.
    [[nodiscard]] u32 GetArchetypeId(Entity e) const;

    const ComponentTypes& Types() const { return _types; }
    ChunkAllocator& Chunks() { return _chunks; }
    const ChunkAllocator& Chunks() const { return _chunks; }

    // Entities with every component in Include and none in Exclude. Matching archetypes are
    // cached per query shape and updated incrementally as new archetypes appear.
    template <class... Include, class... Exclude>
    [[nodiscard]] QueryView<Include...> Query(Without<Exclude...> = {});
    QueryCacheStats GetQueryCacheStats() const { return _queryStats; }

    // Deferred structural changes; applied by Commands().Flush(*this), which is safe to call
    // only outside iteration. Recording is allowed during iteration.
    CommandBuffer& Commands() { return _commands; }

private:
    template <class... Ts>
    friend class QueryView;
    friend class CommandBuffer;

    // Marks the World as being iterated for its lifetime; restores the depth even when
    // the iteration callback throws.
    class IterationGuard {
    public:
        explicit IterationGuard(World& w) : _world(w) { ++_world._iterationDepth; }
        ~IterationGuard() { --_world._iterationDepth; }
        IterationGuard(const IterationGuard&) = delete;
        IterationGuard& operator=(const IterationGuard&) = delete;

    private:
        World& _world;
    };

    void AssertNotIterating() const {
        NUTS_BOLTS_ASSERT(_iterationDepth == 0, "structural change during iteration; use commands()");
    }

    // Entry points for CommandBuffer. SpawnDeferred skips the iteration guard: the empty
    // archetype is never visited by queries, so creating there during iteration is safe.
    Entity SpawnDeferred();
    // Allocates an index and places it in the empty archetype; returns the index to the free
    // list if placing throws, so a failed spawn never loses an index.
    Entity SpawnEmpty();
    // Type-erased add: move-constructs component id from *src (which is destroyed) into e,
    // overwriting an existing value. e must be alive.
    void AddErased(Entity e, ComponentId id, void* src);
    // Type-erased remove; does nothing if e has no such component. e must be alive.
    void RemoveErased(Entity e, ComponentId id);

    // Index into _queryCache of the entry for this shape (created on first use), after
    // testing every archetype created since the entry was last brought up to date.
    u32 FindOrAddQueryCacheEntry(ComponentMask includeTable, ComponentMask excludeTable);

    static constexpr u32 EMPTY_ARCHETYPE = 0;
    static constexpr u32 NO_FREE_INDEX = 0xFFFFFFFF;

    // Returns the archetype for exactly this set of Table components, creating it if needed.
    u32 FindOrCreateArchetype(ComponentMask tableMask);
    // Archetype reached from src by adding (add=true) or removing id; uses and fills the edge cache.
    u32 FindNeighbour(u32 src, ComponentId id, bool isAdding);
    // Moves e's row into archetype dst: shared components are relocated, components missing
    // from dst are destroyed. Columns that exist only in dst are left uninitialized.
    RowSlot Migrate(Entity e, u32 dst);
    // Takes a free index (FIFO) or a fresh one and returns a handle with its current generation.
    Entity AllocateEntity();
    // Bumps the generation of a no-longer-placed index and appends it to the free list.
    void FreeIndex(u32 index);
    // Appends a row for e in archetype arch and records it. Columns are left uninitialized.
    RowSlot Place(Entity e, u32 arch);
    // Address of component id in row slot of archetype arch; the archetype must have that column.
    void* GetComponentAt(u32 arch, RowSlot slot, ComponentId id);

    template <class T>
    SparseSet<T>& GetSparseSet(ComponentId id);

    // Member order matters: _archetypes return chunks to _chunks when destroyed, so
    // _chunks must be declared first (destroyed last).
    ComponentTypes _types;
    ChunkAllocator _chunks;
    std::vector<std::unique_ptr<Archetype>> _archetypes;
    // Table component mask -> archetype id. A u64 key, so lookups never allocate. Only
    // consulted when an edge is not cached yet or by SpawnWith; never iterated for simulation.
    std::map<u64, u32> _archetypeIndex;
    std::array<std::unique_ptr<ISparseStorage>, MAX_COMPONENTS> _sparse;
    std::vector<EntityRecord> _records;
    u32 _freeHead = NO_FREE_INDEX; // oldest free index (reused first)
    u32 _freeTail = NO_FREE_INDEX; // most recently freed index
    u32 _aliveCount = 0;
    // Linear search: there are only a handful of distinct query shapes.
    std::vector<detail::QueryCacheEntry> _queryCache;
    QueryCacheStats _queryStats{0, 0};
    u32 _iterationDepth = 0;
    // Declared after _types (it reads component infos when discarding payloads on destruction).
    CommandBuffer _commands{*this, _types};
};

} // namespace nuts_bolts::ecs

// The order matters: world.inl must precede query.inl.
// clang-format off
#include "ecs/world.inl"
#include "ecs/query.inl"
// clang-format on
