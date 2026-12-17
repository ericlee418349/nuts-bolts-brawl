#pragma once

// Template definitions for World. Included at the end of World.hpp only.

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
T MakeComponent(A&&... args) {
    if constexpr (std::is_constructible_v<T, A&&...>) {
        return T(std::forward<A>(args)...);
    } else {
        return T{std::forward<A>(args)...};
    }
}

} // namespace detail

template <class T>
ComponentId World::RegisterComponent(const char* name) {
    const ComponentId id = _types.RegisterType<T>(name);
    if constexpr (COMPONENT_STORAGE<T> == Storage::Sparse) {
        _sparse[id] = std::make_unique<SparseSet<T>>();
    }
    return id;
}

template <class... Ts>
Entity World::SpawnWith(Ts&&... comps) {
    static_assert(detail::AllDistinct<std::decay_t<Ts>...>::value, "SpawnWith: duplicate component types");
    AssertNotIterating();
    if constexpr (sizeof...(Ts) == 0) {
        return Spawn();
    } else {
        using Values = std::tuple<std::decay_t<Ts>...>;
        constexpr auto INDICES = std::index_sequence_for<Ts...>{};

        // 1. Resolve every id (Table and Sparse) so an unregistered type fails before anything changes.
        const std::array<ComponentId, sizeof...(Ts)> ids{_types.GetId<std::decay_t<Ts>>()...};
        ComponentMask tableMask;
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            ((COMPONENT_STORAGE<std::tuple_element_t<I, Values>> == Storage::Table ? tableMask.Set(ids[I])
                                                                                   : void()),
             ...);
        }(INDICES);

        // 2. Materialize the values: every copy (the only user code that may throw) happens here.
        Values values(std::forward<Ts>(comps)...);

        // 3. Resolve the final archetype once instead of migrating per component.
        const u32 arch = FindOrCreateArchetype(tableMask);

        const Entity e = AllocateEntity();
        RowSlot slot{};
        try {
            slot = Place(e, arch);
        } catch (...) {
            FreeIndex(e.Index());
            throw;
        }

        // 4. Table columns: nothrow moves (registration requires nothrow move construction).
        [&]<std::size_t... I>(std::index_sequence<I...>) {
            (
                [&] {
                    using U = std::tuple_element_t<I, Values>;
                    if constexpr (COMPONENT_STORAGE<U> == Storage::Table) {
                        ::new (GetComponentAt(arch, slot, ids[I])) U(std::move(std::get<I>(values)));
                    }
                }(),
                ...);
        }(INDICES);

        // 5. Sparse storages may allocate. On failure Destroy() undoes everything: it destroys the
        // constructed columns, removes the row and any sparse entries, and frees the index.
        try {
            [&]<std::size_t... I>(std::index_sequence<I...>) {
                (
                    [&] {
                        using U = std::tuple_element_t<I, Values>;
                        if constexpr (COMPONENT_STORAGE<U> == Storage::Sparse) {
                            GetSparseSet<U>(ids[I]).Emplace(e, std::move(std::get<I>(values)));
                        }
                    }(),
                    ...);
            }(INDICES);
        } catch (...) {
            Destroy(e);
            throw;
        }
        return e;
    }
}

template <class T, class... A>
T& World::Add(Entity e, A&&... args) {
    AssertNotIterating();
    NUTS_BOLTS_ASSERT(IsAlive(e), "World::Add: entity is not alive");
    const ComponentId id = _types.GetId<T>();
    if constexpr (COMPONENT_STORAGE<T> == Storage::Sparse) {
        return GetSparseSet<T>(id).Emplace(e, detail::MakeComponent<T>(std::forward<A>(args)...));
    } else {
        // Build the value before touching storage so a throwing constructor leaves e unchanged.
        T value = detail::MakeComponent<T>(std::forward<A>(args)...);
        const EntityRecord& rec = _records[e.Index()];
        if (_archetypes[rec.archetype]->FindColumnIndex(id) >= 0) {
            T& existing = *static_cast<T*>(GetComponentAt(rec.archetype, RowSlot{rec.chunk, rec.row}, id));
            existing = std::move(value);
            return existing;
        }
        const u32 dst = FindNeighbour(rec.archetype, id, true);
        const RowSlot slot = Migrate(e, dst);
        return *::new (GetComponentAt(dst, slot, id)) T(std::move(value));
    }
}

template <class T>
void World::Remove(Entity e) {
    AssertNotIterating();
    NUTS_BOLTS_ASSERT(IsAlive(e), "World::Remove: entity is not alive");
    if (!IsAlive(e)) {
        return;
    }
    const ComponentId id = _types.GetId<T>();
    if constexpr (COMPONENT_STORAGE<T> == Storage::Sparse) {
        GetSparseSet<T>(id).Remove(e);
    } else {
        const u32 src = _records[e.Index()].archetype;
        if (_archetypes[src]->FindColumnIndex(id) < 0) {
            return;
        }
        Migrate(e, FindNeighbour(src, id, false));
    }
}

template <class T>
T* World::Get(Entity e) {
    const ComponentId id = _types.GetId<T>();
    if (!IsAlive(e)) {
        return nullptr;
    }
    if constexpr (COMPONENT_STORAGE<T> == Storage::Sparse) {
        return GetSparseSet<T>(id).Get(e);
    } else {
        const EntityRecord& rec = _records[e.Index()];
        if (_archetypes[rec.archetype]->FindColumnIndex(id) < 0) {
            return nullptr;
        }
        return static_cast<T*>(GetComponentAt(rec.archetype, RowSlot{rec.chunk, rec.row}, id));
    }
}

template <class T>
bool World::Has(Entity e) const {
    const ComponentId id = _types.GetId<T>();
    if (!IsAlive(e)) {
        return false;
    }
    if constexpr (COMPONENT_STORAGE<T> == Storage::Sparse) {
        return _sparse[id]->Contains(e);
    } else {
        return _archetypes[_records[e.Index()].archetype]->FindColumnIndex(id) >= 0;
    }
}

template <class T>
SparseSet<T>& World::GetSparseSet(ComponentId id) {
    NUTS_BOLTS_ASSERT(_sparse[id] != nullptr, "World: sparse storage missing for component");
    return static_cast<SparseSet<T>&>(*_sparse[id]);
}

} // namespace nuts_bolts::ecs
