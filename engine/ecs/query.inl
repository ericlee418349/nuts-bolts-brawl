#pragma once

// Template definitions for QueryView and World::query. Included at the end of world.hpp only.

#include <array>
#include <bit>
#include <cstddef>
#include <span>
#include <tuple>
#include <type_traits>
#include <utility>

namespace nuts_bolts::ecs {

namespace detail {

// Per-chunk access to one included component: a column base pointer for Table
// components, the component's SparseSet for Sparse ones.
template <class T>
using QueryColumn = std::conditional_t<kComponentStorage<T> == Storage::Table, T*, SparseSet<T>*>;

template <class T>
bool hasInColumn(QueryColumn<T> column, Entity e) {
    if constexpr (kComponentStorage<T> == Storage::Table) {
        (void)column;
        (void)e;
        return true;
    } else {
        return column->contains(e);
    }
}

template <class T>
T& getFromColumn(QueryColumn<T> column, Entity e, u32 row) {
    if constexpr (kComponentStorage<T> == Storage::Table) {
        (void)e;
        return column[row];
    } else {
        (void)row;
        return *column->get(e);
    }
}

} // namespace detail

template <class... Include, class... Exclude>
QueryView<Include...> World::query(Without<Exclude...>) {
    static_assert(detail::AllDistinct<Include...>::value, "query: duplicate included component types");
    ComponentMask excludeTable;
    ComponentMask excludeSparse;
    (
        [&] {
            if constexpr (kComponentStorage<Exclude> == Storage::Table) {
                excludeTable.set(types_.getId<Exclude>());
            } else {
                excludeSparse.set(types_.getId<Exclude>());
            }
        }(),
        ...);
    return QueryView<Include...>(*this, excludeTable, excludeSparse);
}

template <class... Ts>
QueryView<Ts...>::QueryView(World& world, ComponentMask excludeTable, ComponentMask excludeSparse)
    : world_(&world), ids_{world.types().template getId<Ts>()...}, excludeTable_(excludeTable),
      excludeSparse_(excludeSparse) {
    std::size_t k = 0;
    ((kComponentStorage<Ts> == Storage::Table ? includeTable_.set(ids_[k++]) : void(++k)), ...);
}

template <class... Ts>
template <class Fn>
void QueryView<Ts...>::each(Fn&& fn) {
    World::IterationGuard guard(*world_);
    if constexpr (kAllSparse) {
        eachInSmallestSparse(fn);
    } else {
        eachInArchetypes(fn);
    }
}

template <class... Ts>
template <class Fn>
void QueryView<Ts...>::eachChunk(Fn&& fn) {
    static_assert(((kComponentStorage<Ts> == Storage::Table) && ...),
                  "eachChunk: only Table components can be viewed as contiguous spans");
    NUTS_BOLTS_ASSERT(excludeSparse_.bits == 0,
                      "eachChunk: Sparse exclusions are filtered per entity; use each");
    World::IterationGuard guard(*world_);
    const u32 cache = world_->findOrAddQueryCacheEntry(includeTable_, excludeTable_);
    // Re-read through the index: a nested query in fn may grow queryCache_. The entry itself
    // cannot change because no archetype can be created while iterating.
    const std::size_t archetypeCount = world_->queryCache_[cache].archetypes.size();
    for (std::size_t i = 0; i < archetypeCount; ++i) {
        Archetype& arch = *world_->archetypes_[world_->queryCache_[cache].archetypes[i]];
        const u32 chunks = arch.chunkCount();
        for (u32 c = 0; c < chunks; ++c) {
            const u32 rows = arch.getRowsInChunk(c);
            if (rows == 0) {
                continue;
            }
            [&]<std::size_t... I>(std::index_sequence<I...>) {
                fn(std::span<const Entity>(arch.getEntities(c), rows), arch.template getColumnSpan<Ts>(c, ids_[I])...);
            }(std::index_sequence_for<Ts...>{});
        }
    }
}

template <class... Ts>
u32 QueryView<Ts...>::count() {
    if constexpr (!kAnySparse) {
        if (excludeSparse_.bits == 0) {
            // Pure Table query: every row of every matching archetype counts.
            const u32 cache = world_->findOrAddQueryCacheEntry(includeTable_, excludeTable_);
            u32 n = 0;
            for (const u32 id : world_->queryCache_[cache].archetypes) {
                n += world_->archetypes_[id]->size();
            }
            return n;
        }
    }
    u32 n = 0;
    each([&n](Entity, Ts&...) { ++n; });
    return n;
}

template <class... Ts>
bool QueryView<Ts...>::passesSparseExclusions(Entity e) const {
    u64 bits = excludeSparse_.bits;
    while (bits != 0) {
        const auto id = static_cast<ComponentId>(std::countr_zero(bits));
        bits &= bits - 1;
        if (world_->sparse_[id]->contains(e)) {
            return false;
        }
    }
    return true;
}

template <class... Ts>
template <class Fn>
void QueryView<Ts...>::eachInArchetypes(Fn& fn) {
    const u32 cache = world_->findOrAddQueryCacheEntry(includeTable_, excludeTable_);
    // See eachChunk for why the entry is re-read through its index.
    const std::size_t archetypeCount = world_->queryCache_[cache].archetypes.size();
    for (std::size_t i = 0; i < archetypeCount; ++i) {
        Archetype& arch = *world_->archetypes_[world_->queryCache_[cache].archetypes[i]];
        const u32 chunks = arch.chunkCount();
        for (u32 c = 0; c < chunks; ++c) {
            [&]<std::size_t... I>(std::index_sequence<I...>) {
                const std::tuple<detail::QueryColumn<Ts>...> columns{[&]() -> detail::QueryColumn<Ts> {
                    if constexpr (kComponentStorage<Ts> == Storage::Table) {
                        return static_cast<Ts*>(arch.getColumn(c, ids_[I]));
                    } else {
                        return &world_->template getSparseSet<Ts>(ids_[I]);
                    }
                }()...};
                const Entity* entities = arch.getEntities(c);
                const u32 rows = arch.getRowsInChunk(c);
                for (u32 row = 0; row < rows; ++row) {
                    const Entity e = entities[row];
                    if constexpr (kAnySparse) {
                        if (!(detail::hasInColumn<Ts>(std::get<I>(columns), e) && ...)) {
                            continue;
                        }
                    }
                    if (excludeSparse_.bits != 0 && !passesSparseExclusions(e)) {
                        continue;
                    }
                    fn(e, detail::getFromColumn<Ts>(std::get<I>(columns), e, row)...);
                }
            }(std::index_sequence_for<Ts...>{});
        }
    }
}

template <class... Ts>
template <class Fn>
void QueryView<Ts...>::eachInSmallestSparse(Fn& fn) {
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        const std::tuple<SparseSet<Ts>*...> sets{&world_->template getSparseSet<Ts>(ids_[I])...};
        const std::array<u32, sizeof...(Ts)> sizes{std::get<I>(sets)->size()...};
        std::size_t smallest = 0;
        for (std::size_t k = 1; k < sizes.size(); ++k) {
            if (sizes[k] < sizes[smallest]) {
                smallest = k;
            }
        }
        auto walk = [&](auto* driver) {
            // Stable for the whole walk: sparse storages cannot change while iterating.
            const std::span<const Entity> entities = driver->entities();
            for (const Entity e : entities) {
                if (!(std::get<I>(sets)->contains(e) && ...)) {
                    continue;
                }
                if (excludeTable_.bits != 0 &&
                    world_->archetypes_[world_->records_[e.index()].archetype]->mask().intersects(
                        excludeTable_)) {
                    continue;
                }
                if (excludeSparse_.bits != 0 && !passesSparseExclusions(e)) {
                    continue;
                }
                fn(e, *std::get<I>(sets)->get(e)...);
            }
        };
        ((I == smallest ? walk(std::get<I>(sets)) : void()), ...);
    }(std::index_sequence_for<Ts...>{});
}

} // namespace nuts_bolts::ecs
