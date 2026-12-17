#pragma once

// Template definitions for QueryView and World::query. Included at the end of World.hpp only.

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
using QueryColumn = std::conditional_t<COMPONENT_STORAGE<T> == Storage::Table, T*, SparseSet<T>*>;

template <class T>
bool HasInColumn(QueryColumn<T> column, Entity e) {
    if constexpr (COMPONENT_STORAGE<T> == Storage::Table) {
        (void)column;
        (void)e;
        return true;
    } else {
        return column->Contains(e);
    }
}

template <class T>
T& GetFromColumn(QueryColumn<T> column, Entity e, u32 row) {
    if constexpr (COMPONENT_STORAGE<T> == Storage::Table) {
        (void)e;
        return column[row];
    } else {
        (void)row;
        return *column->Get(e);
    }
}

} // namespace detail

template <class... Include, class... Exclude>
QueryView<Include...> World::Query(Without<Exclude...>) {
    static_assert(detail::AllDistinct<Include...>::value, "query: duplicate included component types");
    ComponentMask excludeTable;
    ComponentMask excludeSparse;
    (
        [&] {
            if constexpr (COMPONENT_STORAGE<Exclude> == Storage::Table) {
                excludeTable.Set(_types.GetId<Exclude>());
            } else {
                excludeSparse.Set(_types.GetId<Exclude>());
            }
        }(),
        ...);
    return QueryView<Include...>(*this, excludeTable, excludeSparse);
}

template <class... Ts>
QueryView<Ts...>::QueryView(World& world, ComponentMask excludeTable, ComponentMask excludeSparse)
    : _world(&world), _ids{world.Types().template GetId<Ts>()...}, _excludeTable(excludeTable),
      _excludeSparse(excludeSparse) {
    std::size_t k = 0;
    ((COMPONENT_STORAGE<Ts> == Storage::Table ? _includeTable.Set(_ids[k++]) : void(++k)), ...);
}

template <class... Ts>
template <class Fn>
void QueryView<Ts...>::Each(Fn&& fn) {
    World::IterationGuard guard(*_world);
    if constexpr (ALL_SPARSE) {
        EachInSmallestSparse(fn);
    } else {
        EachInArchetypes(fn);
    }
}

template <class... Ts>
template <class Fn>
void QueryView<Ts...>::EachChunk(Fn&& fn) {
    static_assert(((COMPONENT_STORAGE<Ts> == Storage::Table) && ...),
                  "EachChunk: only Table components can be viewed as contiguous spans");
    NUTS_BOLTS_ASSERT(_excludeSparse.bits == 0,
                      "EachChunk: Sparse exclusions are filtered per entity; use Each");
    World::IterationGuard guard(*_world);
    const u32 cache = _world->FindOrAddQueryCacheEntry(_includeTable, _excludeTable);
    // Re-read through the index: a nested query in fn may grow _queryCache. The entry itself
    // cannot change because no archetype can be created while iterating.
    const std::size_t archetypeCount = _world->_queryCache[cache].archetypes.size();
    for (std::size_t i = 0; i < archetypeCount; ++i) {
        Archetype& arch = *_world->_archetypes[_world->_queryCache[cache].archetypes[i]];
        const u32 chunks = arch.ChunkCount();
        for (u32 c = 0; c < chunks; ++c) {
            const u32 rows = arch.GetRowsInChunk(c);
            if (rows == 0) {
                continue;
            }
            [&]<std::size_t... I>(std::index_sequence<I...>) {
                fn(std::span<const Entity>(arch.GetEntities(c), rows), arch.template GetColumnSpan<Ts>(c, _ids[I])...);
            }(std::index_sequence_for<Ts...>{});
        }
    }
}

template <class... Ts>
u32 QueryView<Ts...>::Count() {
    if constexpr (!ANY_SPARSE) {
        if (_excludeSparse.bits == 0) {
            // Pure Table query: every row of every matching archetype counts.
            const u32 cache = _world->FindOrAddQueryCacheEntry(_includeTable, _excludeTable);
            u32 n = 0;
            for (const u32 id : _world->_queryCache[cache].archetypes) {
                n += _world->_archetypes[id]->size();
            }
            return n;
        }
    }
    u32 n = 0;
    Each([&n](Entity, Ts&...) { ++n; });
    return n;
}

template <class... Ts>
bool QueryView<Ts...>::PassesSparseExclusions(Entity e) const {
    u64 bits = _excludeSparse.bits;
    while (bits != 0) {
        const auto id = static_cast<ComponentId>(std::countr_zero(bits));
        bits &= bits - 1;
        if (_world->_sparse[id]->Contains(e)) {
            return false;
        }
    }
    return true;
}

template <class... Ts>
template <class Fn>
void QueryView<Ts...>::EachInArchetypes(Fn& fn) {
    const u32 cache = _world->FindOrAddQueryCacheEntry(_includeTable, _excludeTable);
    // See EachChunk for why the entry is re-read through its index.
    const std::size_t archetypeCount = _world->_queryCache[cache].archetypes.size();
    for (std::size_t i = 0; i < archetypeCount; ++i) {
        Archetype& arch = *_world->_archetypes[_world->_queryCache[cache].archetypes[i]];
        const u32 chunks = arch.ChunkCount();
        for (u32 c = 0; c < chunks; ++c) {
            [&]<std::size_t... I>(std::index_sequence<I...>) {
                const std::tuple<detail::QueryColumn<Ts>...> columns{[&]() -> detail::QueryColumn<Ts> {
                    if constexpr (COMPONENT_STORAGE<Ts> == Storage::Table) {
                        return static_cast<Ts*>(arch.GetColumn(c, _ids[I]));
                    } else {
                        return &_world->template GetSparseSet<Ts>(_ids[I]);
                    }
                }()...};
                const Entity* entities = arch.GetEntities(c);
                const u32 rows = arch.GetRowsInChunk(c);
                for (u32 row = 0; row < rows; ++row) {
                    const Entity e = entities[row];
                    if constexpr (ANY_SPARSE) {
                        if (!(detail::HasInColumn<Ts>(std::get<I>(columns), e) && ...)) {
                            continue;
                        }
                    }
                    if (_excludeSparse.bits != 0 && !PassesSparseExclusions(e)) {
                        continue;
                    }
                    fn(e, detail::GetFromColumn<Ts>(std::get<I>(columns), e, row)...);
                }
            }(std::index_sequence_for<Ts...>{});
        }
    }
}

template <class... Ts>
template <class Fn>
void QueryView<Ts...>::EachInSmallestSparse(Fn& fn) {
    [&]<std::size_t... I>(std::index_sequence<I...>) {
        const std::tuple<SparseSet<Ts>*...> sets{&_world->template GetSparseSet<Ts>(_ids[I])...};
        const std::array<u32, sizeof...(Ts)> sizes{std::get<I>(sets)->size()...};
        std::size_t smallest = 0;
        for (std::size_t k = 1; k < sizes.size(); ++k) {
            if (sizes[k] < sizes[smallest]) {
                smallest = k;
            }
        }
        auto walk = [&](auto* driver) {
            // Stable for the whole walk: sparse storages cannot change while iterating.
            const std::span<const Entity> entities = driver->Entities();
            for (const Entity e : entities) {
                if (!(std::get<I>(sets)->Contains(e) && ...)) {
                    continue;
                }
                if (_excludeTable.bits != 0 &&
                    _world->_archetypes[_world->_records[e.Index()].archetype]->Mask().Intersects(
                        _excludeTable)) {
                    continue;
                }
                if (_excludeSparse.bits != 0 && !PassesSparseExclusions(e)) {
                    continue;
                }
                fn(e, *std::get<I>(sets)->Get(e)...);
            }
        };
        ((I == smallest ? walk(std::get<I>(sets)) : void()), ...);
    }(std::index_sequence_for<Ts...>{});
}

} // namespace nuts_bolts::ecs
