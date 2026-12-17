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
inline constexpr ComponentId kMaxComponents = 64;
inline constexpr ComponentId kInvalidComponent = 0xFFFF;

enum class Storage : u8 { Table, Sparse };

// Fallback way to choose a component's storage: specialize this for T. The specialization
// must be visible in every translation unit that uses T, otherwise those units silently see
// Storage::Table (an ODR violation). Prefer the in-type trait below.
template <class T>
inline constexpr Storage kStorageOf = Storage::Table;

namespace detail {

template <class T>
concept HasStorageTrait = requires {
    { T::kStorage } -> std::convertible_to<Storage>;
};

template <class T>
consteval Storage resolveStorage() {
    if constexpr (HasStorageTrait<T>) {
        return T::kStorage;
    } else {
        return kStorageOf<T>;
    }
}

} // namespace detail

// The storage the engine uses for T. Declaring
//     static constexpr nuts_bolts::ecs::Storage kStorage = nuts_bolts::ecs::Storage::Sparse;
// inside T is preferred: it travels with the type, so every translation unit agrees.
// Without that member, kStorageOf<T> is used.
template <class T>
inline constexpr Storage kComponentStorage = detail::resolveStorage<T>();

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

    void set(ComponentId id) {
        NUTS_BOLTS_ASSERT(id < kMaxComponents, "component id out of range");
        bits |= (u64{1} << id);
    }
    void reset(ComponentId id) {
        NUTS_BOLTS_ASSERT(id < kMaxComponents, "component id out of range");
        bits &= ~(u64{1} << id);
    }
    bool test(ComponentId id) const {
        NUTS_BOLTS_ASSERT(id < kMaxComponents, "component id out of range");
        return (bits >> id) & 1u;
    }
    bool containsAll(ComponentMask other) const { return (bits & other.bits) == other.bits; }
    bool intersects(ComponentMask other) const { return (bits & other.bits) != 0; }

    friend bool operator==(ComponentMask, ComponentMask) = default;
};

namespace detail {

// Process-wide dense index per C++ type, assigned on first use. It is only a lookup key into
// each World's ComponentTypes table and never affects component ids, iteration order or hashes,
// so its run-to-run assignment order does not matter for determinism.
u32 allocateTypeIndex();

template <class T>
u32 getTypeIndex() {
    static const u32 index = allocateTypeIndex();
    return index;
}

template <class T>
void moveConstructImpl(void* dst, void* src) {
    T* s = static_cast<T*>(src);
    ::new (dst) T(std::move(*s));
    s->~T();
}

template <class T>
void destroyImpl(void* p) {
    static_cast<T*>(p)->~T();
}

} // namespace detail

// One registry per World. Ids are assigned in registration order.
class ComponentTypes {
public:
    template <class T>
    ComponentId registerType(const char* name) {
        static_assert(std::is_nothrow_move_constructible_v<T>,
                      "components must be nothrow move constructible");
        const u32 typeIndex = detail::getTypeIndex<T>();
        NUTS_BOLTS_ASSERT(lookUpId(typeIndex) == kInvalidComponent, "component type registered twice");
        NUTS_BOLTS_ASSERT(infos_.size() < kMaxComponents, "too many component types");
        const ComponentId id = static_cast<ComponentId>(infos_.size());
        // Registration happens at World setup, so growing the lookup table here is fine.
        if (byTypeIndex_.size() <= typeIndex) {
            byTypeIndex_.resize(typeIndex + 1, kInvalidComponent);
        }
        infos_.push_back(ComponentInfo{name, static_cast<u32>(sizeof(T)), static_cast<u32>(alignof(T)),
                                       kComponentStorage<T>,
                                       std::is_trivially_copyable_v<T> && std::is_trivially_destructible_v<T>,
                                       &detail::moveConstructImpl<T>, &detail::destroyImpl<T>});
        byTypeIndex_[typeIndex] = id;
        return id;
    }

    template <class T>
    ComponentId getId() const {
        const ComponentId found = lookUpId(detail::getTypeIndex<T>());
        NUTS_BOLTS_ASSERT(found != kInvalidComponent, "component type not registered");
        // Catches a kStorageOf specialization that was visible at registration but not here.
        NUTS_BOLTS_ASSERT(
            found == kInvalidComponent || infos_[found].storage == kComponentStorage<T>,
            "component storage differs from its registration (kStorageOf specialization not visible?)");
        return found;
    }

    const ComponentInfo& getInfo(ComponentId id) const;
    u32 count() const;

private:
    // O(1): one bounds check and one load.
    ComponentId lookUpId(u32 typeIndex) const {
        return typeIndex < byTypeIndex_.size() ? byTypeIndex_[typeIndex] : kInvalidComponent;
    }

    FixedVector<ComponentInfo, kMaxComponents> infos_;
    // Indexed by detail::typeIndex<T>(); kInvalidComponent for types this World never registered.
    std::vector<ComponentId> byTypeIndex_;
};

} // namespace nuts_bolts::ecs
