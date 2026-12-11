#pragma once

#include <concepts>
#include <new>
#include <type_traits>
#include <utility>

#include "core/assert.hpp"
#include "core/fixed_vector.hpp"
#include "core/types.hpp"

namespace po::ecs {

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
//     static constexpr po::ecs::Storage kStorage = po::ecs::Storage::Sparse;
// inside T is preferred: it travels with the type, so every translation unit agrees.
// Without that member, kStorageOf<T> is used.
template <class T>
inline constexpr Storage kComponentStorage = detail::resolveStorage<T>();

struct ComponentInfo {
    const char* name;
    u32 size;
    u32 align;
    Storage storage;
    bool trivial;
    void (*moveConstruct)(void* dst, void* src); // move-constructs into dst, then destroys src
    void (*destroy)(void* p);
};

struct ComponentMask {
    u64 bits = 0;

    void set(ComponentId id) {
        PO_ASSERT(id < kMaxComponents, "component id out of range");
        bits |= (u64{1} << id);
    }
    void reset(ComponentId id) {
        PO_ASSERT(id < kMaxComponents, "component id out of range");
        bits &= ~(u64{1} << id);
    }
    bool test(ComponentId id) const {
        PO_ASSERT(id < kMaxComponents, "component id out of range");
        return (bits >> id) & 1u;
    }
    bool containsAll(ComponentMask other) const { return (bits & other.bits) == other.bits; }
    bool intersects(ComponentMask other) const { return (bits & other.bits) != 0; }

    friend bool operator==(ComponentMask, ComponentMask) = default;
};

namespace detail {

// The address of TypeKey<T>::value uniquely identifies T without RTTI.
// It must stay non-const: identical const objects are read-only COMDAT candidates that
// the linker (e.g. MSVC /OPT:ICF) may fold to one address, which would break uniqueness.
template <class T>
struct TypeKey {
    static inline char value{};
};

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
        const void* key = &detail::TypeKey<T>::value;
        PO_ASSERT(find(key) == kInvalidComponent, "component type registered twice");
        PO_ASSERT(infos_.size() < kMaxComponents, "too many component types");
        const ComponentId id = static_cast<ComponentId>(infos_.size());
        infos_.push_back(ComponentInfo{name, static_cast<u32>(sizeof(T)), static_cast<u32>(alignof(T)),
                                       kComponentStorage<T>,
                                       std::is_trivially_copyable_v<T> && std::is_trivially_destructible_v<T>,
                                       &detail::moveConstructImpl<T>, &detail::destroyImpl<T>});
        keys_.push_back(key);
        return id;
    }

    template <class T>
    ComponentId id() const {
        const ComponentId found = find(&detail::TypeKey<T>::value);
        PO_ASSERT(found != kInvalidComponent, "component type not registered");
        // Catches a kStorageOf specialization that was visible at registration but not here.
        PO_ASSERT(found == kInvalidComponent || infos_[found].storage == kComponentStorage<T>,
                  "component storage differs from its registration (kStorageOf specialization not visible?)");
        return found;
    }

    const ComponentInfo& info(ComponentId id) const;
    u32 count() const;

private:
    // Linear search; the table is never iterated for simulation purposes.
    ComponentId find(const void* key) const;

    FixedVector<ComponentInfo, kMaxComponents> infos_;
    FixedVector<const void*, kMaxComponents> keys_;
};

} // namespace po::ecs
