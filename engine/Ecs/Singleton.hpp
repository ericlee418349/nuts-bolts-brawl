#pragma once

#include "Core/Assert.hpp"
#include "Ecs/World.hpp"

namespace nuts_bolts::ecs {

// The one T in the World: singleton resources are entities carrying a single resource
// component (docs/coding-standards.md 3.2). Asserts unless exactly one entity has a T.
// The returned reference is valid until the next structural change.
template <class T>
T& GetSingleton(World& w) {
    T* found = nullptr;
    u32 count = 0;
    w.Query<T>().Each([&](Entity, T& value) {
        found = &value;
        ++count;
    });
    NUTS_BOLTS_ASSERT(count == 1, "expected exactly one singleton of this type");
    return *found;
}

// The one T, or nullptr if there is none. Asserts if there is more than one.
template <class T>
T* FindSingleton(World& w) {
    T* found = nullptr;
    u32 count = 0;
    w.Query<T>().Each([&](Entity, T& value) {
        found = &value;
        ++count;
    });
    NUTS_BOLTS_ASSERT(count <= 1, "more than one singleton of this type");
    return found;
}

} // namespace nuts_bolts::ecs
