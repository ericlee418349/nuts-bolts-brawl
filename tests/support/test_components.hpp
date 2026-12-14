#pragma once

// Shared test component types. Keeping them in one header keeps the kStorageOf
// specialization consistent across translation units (ODR). Stunned exercises the
// kStorageOf fallback; Poisoned exercises the preferred in-type kStorage trait.

#include "ecs/component.hpp"

namespace nuts_bolts::test {

struct Pos {
    float x, y;
};
struct Vel {
    float x, y;
};
struct Tag {};
struct alignas(64) Big {
    float v[16];
};
struct Stunned {
    float t;
};
struct Poisoned {
    static constexpr nuts_bolts::ecs::Storage kStorage = nuts_bolts::ecs::Storage::Sparse;
    float dps;
};

} // namespace nuts_bolts::test

template <>
inline constexpr nuts_bolts::ecs::Storage nuts_bolts::ecs::kStorageOf<nuts_bolts::test::Stunned> =
    nuts_bolts::ecs::Storage::Sparse;
