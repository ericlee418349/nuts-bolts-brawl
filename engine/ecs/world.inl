#pragma once

// Template definitions for World. Included at the end of world.hpp only.

#include <array>
#include <cstddef>
#include <new>
#include <tuple>
#include <type_traits>
#include <utility>

namespace nuts_bolts::ecs {

namespace detail {

template <class... Ts>
struct AllDistinct : std::true_type {};

template <class T, class... Rest>
struct AllDistinct<T, Rest...>
    : std::bool_constant<(!std::is_same_v<T, Rest> && ...) && AllDistinct<Rest...>::value> {};

// T(args...) when such a constructor exists, otherwise aggregate initialization T{args...}.
template <class T, class... A>
T makeComponent(A&&... args) {
    if constexpr (std::is_constructible_v<T, A&&...>) {
        return T(std::forward<A>(args)...);
    } else {
        return T{std::forward<A>(args)...};
    }
}

} // namespace detail

template <class T>
ComponentId World::registerComponent(const char* name) {
    const ComponentId id = types_.registerType<T>(name);
    if constexpr (kComponentStorage<T> == Storage::Sparse) {
        sparse_[id] = std::make_unique<SparseSet<T>>();
    }
    return id;
}

template <class... Ts>
Entity World::spawnWith(Ts&&... comps) {
    static_assert(detail::AllDistinct<std::decay_t<Ts>...>::value, "spawnWith: duplicate component types");
    assertNotIterating();
    if constexpr (sizeof...(Ts) == 0) {
        return spawn();
    } else {
        using Values = std::tuple<std::decay_t<Ts>...>;
        constexpr auto kIndices = std::index_sequence_for<Ts...>{};

        // 1. Resolve every id (Table and Sparse) so an unregistered type fails before anything changes.
        const std::array<ComponentId, sizeof...(Ts)> ids{types_.getId<std::decay_t<Ts>>()...};
        ComponentMask tableMask;
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            ((kComponentStorage<std::tuple_element_t<I, Values>> == Storage::Table ? tableMask.set(ids[I])
                                                                                   : void()),
             ...);
        }(kIndices);

        // 2. Materialize the values: every copy (the only user code that may throw) happens here.
        Values values(std::forward<Ts>(comps)...);

        // 3. Resolve the final archetype once instead of migrating per component.
        const u32 arch = findOrCreateArchetype(tableMask);

        const Entity e = allocateEntity();
        RowSlot slot{};
        try {
            slot = place(e, arch);
        } catch (...) {
            freeIndex(e.index());
            throw;
        }

        // 4. Table columns: nothrow moves (registration requires nothrow move construction).
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (
                [&] {
                    using U = std::tuple_element_t<I, Values>;
                    if constexpr (kComponentStorage<U> == Storage::Table) {
                        ::new (getComponentAt(arch, slot, ids[I])) U(std::move(std::get<I>(values)));
                    }
                }(),
                ...);
        }(kIndices);

        // 5. Sparse storages may allocate. On failure destroy() undoes everything: it destroys the
        // constructed columns, removes the row and any sparse entries, and frees the index.
        try {
            [&]<std::size_t... I>(std::index_sequence<I...>) {
                (
                    [&] {
                        using U = std::tuple_element_t<I, Values>;
                        if constexpr (kComponentStorage<U> == Storage::Sparse) {
                            getSparseSet<U>(ids[I]).emplace(e, std::move(std::get<I>(values)));
                        }
                    }(),
                    ...);
            }(kIndices);
        } catch (...) {
            destroy(e);
            throw;
        }
        return e;
    }
}

template <class T, class... A>
T& World::add(Entity e, A&&... args) {
    assertNotIterating();
    NUTS_BOLTS_ASSERT(isAlive(e), "World::add: entity is not alive");
    const ComponentId id = types_.getId<T>();
    if constexpr (kComponentStorage<T> == Storage::Sparse) {
        return getSparseSet<T>(id).emplace(e, detail::makeComponent<T>(std::forward<A>(args)...));
    } else {
        // Build the value before touching storage so a throwing constructor leaves e unchanged.
        T value = detail::makeComponent<T>(std::forward<A>(args)...);
        const EntityRecord& rec = records_[e.index()];
        if (archetypes_[rec.archetype]->findColumnIndex(id) >= 0) {
            T& existing = *static_cast<T*>(getComponentAt(rec.archetype, RowSlot{rec.chunk, rec.row}, id));
            existing = std::move(value);
            return existing;
        }
        const u32 dst = findNeighbour(rec.archetype, id, true);
        const RowSlot slot = migrate(e, dst);
        return *::new (getComponentAt(dst, slot, id)) T(std::move(value));
    }
}

template <class T>
void World::remove(Entity e) {
    assertNotIterating();
    NUTS_BOLTS_ASSERT(isAlive(e), "World::remove: entity is not alive");
    if (!isAlive(e)) {
        return;
    }
    const ComponentId id = types_.getId<T>();
    if constexpr (kComponentStorage<T> == Storage::Sparse) {
        getSparseSet<T>(id).remove(e);
    } else {
        const u32 src = records_[e.index()].archetype;
        if (archetypes_[src]->findColumnIndex(id) < 0) {
            return;
        }
        migrate(e, findNeighbour(src, id, false));
    }
}

template <class T>
T* World::get(Entity e) {
    const ComponentId id = types_.getId<T>();
    if (!isAlive(e)) {
        return nullptr;
    }
    if constexpr (kComponentStorage<T> == Storage::Sparse) {
        return getSparseSet<T>(id).get(e);
    } else {
        const EntityRecord& rec = records_[e.index()];
        if (archetypes_[rec.archetype]->findColumnIndex(id) < 0) {
            return nullptr;
        }
        return static_cast<T*>(getComponentAt(rec.archetype, RowSlot{rec.chunk, rec.row}, id));
    }
}

template <class T>
bool World::has(Entity e) const {
    const ComponentId id = types_.getId<T>();
    if (!isAlive(e)) {
        return false;
    }
    if constexpr (kComponentStorage<T> == Storage::Sparse) {
        return sparse_[id]->contains(e);
    } else {
        return archetypes_[records_[e.index()].archetype]->findColumnIndex(id) >= 0;
    }
}

template <class T>
SparseSet<T>& World::getSparseSet(ComponentId id) {
    NUTS_BOLTS_ASSERT(sparse_[id] != nullptr, "World: sparse storage missing for component");
    return static_cast<SparseSet<T>&>(*sparse_[id]);
}

} // namespace nuts_bolts::ecs
