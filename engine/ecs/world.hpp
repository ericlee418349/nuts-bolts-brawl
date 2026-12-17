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
// archetype is kNoArchetype while the index is free; chunk then holds the next index of the
// intrusive FIFO free list (kNoFreeIndex at the tail), so recycling never allocates.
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
    ComponentId registerComponent(const char* name);

    // Creates an entity in the empty archetype.
    Entity spawn();
    // Creates an entity directly in the archetype for the Table components among Ts,
    // and stores the Sparse ones in their sparse sets. If resolving an id asserts (with a
    // throwing handler) or a copy/allocation throws, no entity is created and no component is
    // leaked. Observable leftovers: a newly created (empty) archetype may remain, and an entity
    // index that was taken goes back to the end of the free list with a bumped generation.
    template <class... Ts>
    Entity spawnWith(Ts&&... comps);

    // Destroys Table components, removes e from every sparse storage, bumps the
    // generation and queues the index for reuse (FIFO).
    void destroy(Entity e);
    [[nodiscard]] bool isAlive(Entity e) const;

    // Constructs T from args; overwrites the value if e already has a T.
    template <class T, class... A>
    T& add(Entity e, A&&... args);
    // Does nothing if e has no T.
    template <class T>
    void remove(Entity e);
    // nullptr if e is not alive or has no T.
    template <class T>
    [[nodiscard]] T* get(Entity e);
    template <class T>
    [[nodiscard]] bool has(Entity e) const;

    u32 entityCount() const { return aliveCount_; }
    // Entity slots ever handed out (live, dead and free): grows only past the high-water mark.
    u32 entitySlotCount() const { return static_cast<u32>(records_.size()); }
    u32 archetypeCount() const { return static_cast<u32>(archetypes_.size()); }
    const Archetype& getArchetype(u32 id) const;
    // Archetype id of a live entity, kNoArchetype if e is not alive.
    [[nodiscard]] u32 getArchetypeId(Entity e) const;

    const ComponentTypes& types() const { return types_; }
    ChunkAllocator& chunks() { return chunks_; }
    const ChunkAllocator& chunks() const { return chunks_; }

    // Entities with every component in Include and none in Exclude. Matching archetypes are
    // cached per query shape and updated incrementally as new archetypes appear.
    template <class... Include, class... Exclude>
    [[nodiscard]] QueryView<Include...> query(Without<Exclude...> = {});
    QueryCacheStats queryCacheStats() const { return queryStats_; }

    // Deferred structural changes; applied by commands().flush(*this), which is safe to call
    // only outside iteration. Recording is allowed during iteration.
    CommandBuffer& commands() { return commands_; }

private:
    template <class... Ts>
    friend class QueryView;
    friend class CommandBuffer;

    // Marks the World as being iterated for its lifetime; restores the depth even when
    // the iteration callback throws.
    class IterationGuard {
    public:
        explicit IterationGuard(World& w) : world_(w) { ++world_.iterationDepth_; }
        ~IterationGuard() { --world_.iterationDepth_; }
        IterationGuard(const IterationGuard&) = delete;
        IterationGuard& operator=(const IterationGuard&) = delete;

    private:
        World& world_;
    };

    void assertNotIterating() const {
        NUTS_BOLTS_ASSERT(iterationDepth_ == 0, "structural change during iteration; use commands()");
    }

    // Entry points for CommandBuffer. spawnDeferred skips the iteration guard: the empty
    // archetype is never visited by queries, so creating there during iteration is safe.
    Entity spawnDeferred();
    // Allocates an index and places it in the empty archetype; returns the index to the free
    // list if placing throws, so a failed spawn never loses an index.
    Entity spawnEmpty();
    // Type-erased add: move-constructs component id from *src (which is destroyed) into e,
    // overwriting an existing value. e must be alive.
    void addErased(Entity e, ComponentId id, void* src);
    // Type-erased remove; does nothing if e has no such component. e must be alive.
    void removeErased(Entity e, ComponentId id);

    // Index into queryCache_ of the entry for this shape (created on first use), after
    // testing every archetype created since the entry was last brought up to date.
    u32 findOrAddQueryCacheEntry(ComponentMask includeTable, ComponentMask excludeTable);

    static constexpr u32 kEmptyArchetype = 0;
    static constexpr u32 kNoFreeIndex = 0xFFFFFFFF;

    // Returns the archetype for exactly this set of Table components, creating it if needed.
    u32 findOrCreateArchetype(ComponentMask tableMask);
    // Archetype reached from src by adding (add=true) or removing id; uses and fills the edge cache.
    u32 findNeighbour(u32 src, ComponentId id, bool isAdding);
    // Moves e's row into archetype dst: shared components are relocated, components missing
    // from dst are destroyed. Columns that exist only in dst are left uninitialized.
    RowSlot migrate(Entity e, u32 dst);
    // Takes a free index (FIFO) or a fresh one and returns a handle with its current generation.
    Entity allocateEntity();
    // Bumps the generation of a no-longer-placed index and appends it to the free list.
    void freeIndex(u32 index);
    // Appends a row for e in archetype arch and records it. Columns are left uninitialized.
    RowSlot place(Entity e, u32 arch);
    // Address of component id in row slot of archetype arch; the archetype must have that column.
    void* getComponentAt(u32 arch, RowSlot slot, ComponentId id);

    template <class T>
    SparseSet<T>& getSparseSet(ComponentId id);

    // Member order matters: archetypes_ return chunks to chunks_ when destroyed, so
    // chunks_ must be declared first (destroyed last).
    ComponentTypes types_;
    ChunkAllocator chunks_;
    std::vector<std::unique_ptr<Archetype>> archetypes_;
    // Table component mask -> archetype id. A u64 key, so lookups never allocate. Only
    // consulted when an edge is not cached yet or by spawnWith; never iterated for simulation.
    std::map<u64, u32> archetypeIndex_;
    std::array<std::unique_ptr<ISparseStorage>, kMaxComponents> sparse_;
    std::vector<EntityRecord> records_;
    u32 freeHead_ = kNoFreeIndex; // oldest free index (reused first)
    u32 freeTail_ = kNoFreeIndex; // most recently freed index
    u32 aliveCount_ = 0;
    // Linear search: there are only a handful of distinct query shapes.
    std::vector<detail::QueryCacheEntry> queryCache_;
    QueryCacheStats queryStats_{0, 0};
    u32 iterationDepth_ = 0;
    // Declared after types_ (it reads component infos when discarding payloads on destruction).
    CommandBuffer commands_{*this, types_};
};

} // namespace nuts_bolts::ecs

// The order matters: world.inl must precede query.inl.
// clang-format off
#include "ecs/world.inl"
#include "ecs/query.inl"
// clang-format on
