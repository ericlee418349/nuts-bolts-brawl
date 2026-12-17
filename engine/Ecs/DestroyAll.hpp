#pragma once

#include <array>

#include "Core/Types.hpp"
#include "Ecs/World.hpp"

namespace nuts_bolts::ecs {

// Destroys every entity that has a T, without allocating. Not for use during iteration.
template <class T>
void DestroyAll(World& w) {
    std::array<Entity, 64> batch{};
    u32 count = 0;
    do {
        count = 0;
        w.Query<T>().Each([&](Entity e, const T&) {
            if (count < batch.size()) {
                batch[count++] = e;
            }
        });
        for (u32 i = 0; i < count; ++i) {
            w.Destroy(batch[i]);
        }
    } while (count == batch.size());
}

} // namespace nuts_bolts::ecs
