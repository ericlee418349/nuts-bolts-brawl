#pragma once

#include <concepts>
#include <new>
#include <type_traits>
#include <utility>
#include <vector>

#include "core/assert.hpp"
#include "core/fixed_vector.hpp"
#include "core/types.hpp"

namespace nuts_bolts::ecs {

using ComponentId = u16;
inline constexpr ComponentId MAX_COMPONENTS = 64;
inline constexpr ComponentId INVALID_COMPONENT = 0xFFFF;

enum class Storage : u8 { Table, Sparse };

// Fallback way to choose a component's storage: specialize this for T. The specialization
// must be visible in every translation unit that uses T, otherwise those units silently see
// Storage::Table (an ODR violation). Prefer the in-type trait below.
template <class T>
inline constexpr Storage STORAGE_OF = Storage::Table;

namespace detail {

template <class T>
concept HasStorageTrait = requires {
    { T::STORAGE } -> std::convertible_to<Storage>;
};

template <class T>
consteval Storage ResolveStorage() {
    if constexpr (HasStorageTrait<T>) {
        return T::STORAGE;
    } else {
        return STORAGE_OF<T>;
    }
}

} // namespace detail

// The storage the engine uses for T. Declaring
//     static constexpr nuts_bolts::ecs::Storage STORAGE = nuts_bolts::ecs::Storage::Sparse;
// inside T is preferred: it travels with the type, so every translation unit agrees.
// Without that member, STORAGE_OF<T> is used.
template <class T>
inline constexpr Storage COMPONENT_STORAGE = detail::ResolveStorage<T>();

struct ComponentInfo {
    const char* name;
    u32 size;
    u32 align;
    Storage storage;
    bool isTrivial;
    void (*moveConstruct)(void* dst, void* src); // move-constructs into dst, then destroys src
    void (*destroy)(void* p);
};

struct ComponentMask {
    u64 bits = 0;

    void Set(ComponentId id) {
        NUTS_BOLTS_ASSERT(id < MAX_COMPONENTS, "component id out of range");
        bits |= (u64{1} << id);
    }
    void Reset(ComponentId id) {
        NUTS_BOLTS_ASSERT(id < MAX_COMPONENTS, "component id out of range");
        bits &= ~(u64{1} << id);
    }
    bool Test(ComponentId id) const {
        NUTS_BOLTS_ASSERT(id < MAX_COMPONENTS, "component id out of range");
        return (bits >> id) & 1u;
    }
    bool ContainsAll(ComponentMask other) const { return (bits & other.bits) == other.bits; }
    bool Intersects(ComponentMask other) const { return (bits & other.bits) != 0; }

    friend bool operator==(ComponentMask, ComponentMask) = default;
};

namespace detail {

// Process-wide dense index per C++ type, assigned on first use. It is only a lookup key into
// each World's ComponentTypes table and never affects component ids, iteration order or hashes,
// so its run-to-run assignment order does not matter for determinism.
u32 AllocateTypeIndex();

template <class T>
u32 GetTypeIndex() {
    static const u32 INDEX = AllocateTypeIndex();
    return INDEX;
}

template <class T>
void MoveConstructImpl(void* dst, void* src) {
    T* s = static_cast<T*>(src);
    ::new (dst) T(std::move(*s));
    s->~T();
}

template <class T>
void DestroyImpl(void* p) {
    static_cast<T*>(p)->~T();
}

} // namespace detail

// One registry per World. Ids are assigned in registration order.
class ComponentTypes {
public:
    template <class T>
    ComponentId RegisterType(const char* name) {
        static_assert(std::is_nothrow_move_constructible_v<T>,
                      "components must be nothrow move constructible");
        const u32 typeIndex = detail::GetTypeIndex<T>();
        NUTS_BOLTS_ASSERT(LookUpId(typeIndex) == INVALID_COMPONENT, "component type registered twice");
        NUTS_BOLTS_ASSERT(_infos.size() < MAX_COMPONENTS, "too many component types");
        const ComponentId id = static_cast<ComponentId>(_infos.size());
        // Registration happens at World setup, so growing the lookup table here is fine.
        if (_byTypeIndex.size() <= typeIndex) {
            _byTypeIndex.resize(typeIndex + 1, INVALID_COMPONENT);
        }
        _infos.push_back(ComponentInfo{name, static_cast<u32>(sizeof(T)), static_cast<u32>(alignof(T)),
                                       COMPONENT_STORAGE<T>,
                                       std::is_trivially_copyable_v<T> && std::is_trivially_destructible_v<T>,
                                       &detail::MoveConstructImpl<T>, &detail::DestroyImpl<T>});
        _byTypeIndex[typeIndex] = id;
        return id;
    }

    template <class T>
    ComponentId GetId() const {
        const ComponentId found = LookUpId(detail::GetTypeIndex<T>());
        NUTS_BOLTS_ASSERT(found != INVALID_COMPONENT, "component type not registered");
        // Catches a STORAGE_OF specialization that was visible at registration but not here.
        NUTS_BOLTS_ASSERT(
            found == INVALID_COMPONENT || _infos[found].storage == COMPONENT_STORAGE<T>,
            "component storage differs from its registration (STORAGE_OF specialization not visible?)");
        return found;
    }

    const ComponentInfo& GetInfo(ComponentId id) const;
    u32 Count() const;

private:
    // O(1): one bounds check and one load.
    ComponentId LookUpId(u32 typeIndex) const {
        return typeIndex < _byTypeIndex.size() ? _byTypeIndex[typeIndex] : INVALID_COMPONENT;
    }

    FixedVector<ComponentInfo, MAX_COMPONENTS> _infos;
    // Indexed by detail::GetTypeIndex<T>(); INVALID_COMPONENT for types this World never registered.
    std::vector<ComponentId> _byTypeIndex;
};

} // namespace nuts_bolts::ecs
