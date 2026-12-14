#pragma once

#include <array>
#include <span>
#include <vector>

#include "core/types.hpp"
#include "ecs/component.hpp"
#include "ecs/entity.hpp"

namespace nuts_bolts::ecs {

class World;

// Marks component types an entity must NOT have. May name Table components (filtered
// per archetype) and Sparse components (filtered per entity).
template <class... Ts>
struct Without {};

struct QueryCacheStats {
    u64 lookups;           // cache lookups (one per archetype-based each/eachChunk/count)
    u64 archetypesScanned; // archetypes tested against a cache entry, summed over all entries
};

namespace detail {

// Matching archetype ids for one (include Table mask, exclude Table mask) pair. Sparse
// exclusions do not affect archetype matching, so they are not part of the key.
struct QueryCacheEntry {
    ComponentMask include;
    ComponentMask exclude;
    std::vector<u32> archetypes; // ascending, because archetypes are scanned in id order
    u32 scannedUpTo = 0;         // archetype ids below this have been tested
};

} // namespace detail

// A query over entities that have every component in Ts and none of the excluded ones.
// Obtained from World::query; cheap to create and meant to be used immediately.
//
// Iteration order: archetype id ascending, then chunk ascending, then row ascending.
// When every component in Ts is Sparse, the smallest SparseSet is walked in dense order.
// Structural changes (spawn/destroy/add/remove) assert while each/eachChunk is running.
template <class... Ts>
class QueryView {
    static_assert(sizeof...(Ts) > 0, "a query must include at least one component");

public:
    // fn(Entity, Ts&...)
    template <class Fn>
    void each(Fn&& fn);
    // fn(std::span<const Entity>, std::span<Ts>...), once per non-empty chunk. Table components
    // only. The entity span is read-only: rewriting it would desynchronize the World's records.
    template <class Fn>
    void eachChunk(Fn&& fn);
    u32 count();

private:
    friend class World;

    static constexpr bool kAllSparse = ((kComponentStorage<Ts> == Storage::Sparse) && ...);
    static constexpr bool kAnySparse = ((kComponentStorage<Ts> == Storage::Sparse) || ...);

    QueryView(World& world, ComponentMask excludeTable, ComponentMask excludeSparse);

    // True if e is in none of the excluded sparse storages.
    bool passesSparseExclusions(Entity e) const;
    template <class Fn>
    void eachInArchetypes(Fn& fn);
    template <class Fn>
    void eachInSmallestSparse(Fn& fn);

    World* world_;
    std::array<ComponentId, sizeof...(Ts)> ids_;
    ComponentMask includeTable_;
    ComponentMask excludeTable_;
    ComponentMask excludeSparse_;
};

} // namespace nuts_bolts::ecs

// QueryView's member templates need the complete World; world.hpp includes query.inl.
#include "ecs/world.hpp"
