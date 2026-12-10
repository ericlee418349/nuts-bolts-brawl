#pragma once

// Template definitions for World. Included at the end of world.hpp only.

#include <algorithm>
#include <new>
#include <type_traits>
#include <utility>

namespace po::ecs {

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
    if constexpr (kStorageOf<T> == Storage::Sparse) {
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
        // Resolve the final archetype once instead of migrating per component.
        std::vector<ComponentId> tableIds;
        tableIds.reserve(sizeof...(Ts));
        (
            [&] {
                if constexpr (kStorageOf<std::decay_t<Ts>> == Storage::Table) {
                    tableIds.push_back(types_.id<std::decay_t<Ts>>());
                }
            }(),
            ...);
        std::sort(tableIds.begin(), tableIds.end());
        const u32 arch = findOrCreateArchetype(tableIds);

        const Entity e = allocateEntity();
        const RowSlot slot = place(e, arch);
        (constructIn(e, arch, slot, std::forward<Ts>(comps)), ...);
        return e;
    }
}

template <class T, class... A>
T& World::add(Entity e, A&&... args) {
    assertNotIterating();
    PO_ASSERT(alive(e), "World::add: entity is not alive");
    const ComponentId id = types_.id<T>();
    if constexpr (kStorageOf<T> == Storage::Sparse) {
        return sparseOf<T>(id).emplace(e, detail::makeComponent<T>(std::forward<A>(args)...));
    } else {
        // Build the value before touching storage so a throwing constructor leaves e unchanged.
        T value = detail::makeComponent<T>(std::forward<A>(args)...);
        const EntityRecord& rec = records_[e.index()];
        if (archetypes_[rec.archetype]->columnIndex(id) >= 0) {
            T& existing = *static_cast<T*>(componentAt(rec.archetype, RowSlot{rec.chunk, rec.row}, id));
            existing = std::move(value);
            return existing;
        }
        const u32 dst = neighbour(rec.archetype, id, true);
        const RowSlot slot = migrate(e, dst);
        return *::new (componentAt(dst, slot, id)) T(std::move(value));
    }
}

template <class T>
void World::remove(Entity e) {
    assertNotIterating();
    PO_ASSERT(alive(e), "World::remove: entity is not alive");
    if (!alive(e)) {
        return;
    }
    const ComponentId id = types_.id<T>();
    if constexpr (kStorageOf<T> == Storage::Sparse) {
        sparseOf<T>(id).remove(e);
    } else {
        const u32 src = records_[e.index()].archetype;
        if (archetypes_[src]->columnIndex(id) < 0) {
            return;
        }
        migrate(e, neighbour(src, id, false));
    }
}

template <class T>
T* World::get(Entity e) {
    const ComponentId id = types_.id<T>();
    if (!alive(e)) {
        return nullptr;
    }
    if constexpr (kStorageOf<T> == Storage::Sparse) {
        return sparseOf<T>(id).get(e);
    } else {
        const EntityRecord& rec = records_[e.index()];
        if (archetypes_[rec.archetype]->columnIndex(id) < 0) {
            return nullptr;
        }
        return static_cast<T*>(componentAt(rec.archetype, RowSlot{rec.chunk, rec.row}, id));
    }
}

template <class T>
bool World::has(Entity e) const {
    const ComponentId id = types_.id<T>();
    if (!alive(e)) {
        return false;
    }
    if constexpr (kStorageOf<T> == Storage::Sparse) {
        return sparse_[id]->contains(e);
    } else {
        return archetypes_[records_[e.index()].archetype]->columnIndex(id) >= 0;
    }
}

template <class T>
void World::constructIn(Entity e, u32 arch, RowSlot slot, T&& value) {
    using U = std::decay_t<T>;
    const ComponentId id = types_.id<U>();
    if constexpr (kStorageOf<U> == Storage::Sparse) {
        sparseOf<U>(id).emplace(e, U(std::forward<T>(value)));
    } else {
        ::new (componentAt(arch, slot, id)) U(std::forward<T>(value));
    }
}

template <class T>
SparseSet<T>& World::sparseOf(ComponentId id) {
    PO_ASSERT(sparse_[id] != nullptr, "World: sparse storage missing for component");
    return static_cast<SparseSet<T>&>(*sparse_[id]);
}

} // namespace po::ecs
