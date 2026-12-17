#pragma once

// Shared test component types. Keeping them in one header keeps the STORAGE_OF
// specialization consistent across translation units (ODR). Stunned exercises the
// STORAGE_OF fallback; Poisoned exercises the preferred in-type STORAGE trait.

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
    static constexpr nuts_bolts::ecs::Storage STORAGE = nuts_bolts::ecs::Storage::Sparse;
    float dps;
};

} // namespace nuts_bolts::test

template <>
inline constexpr nuts_bolts::ecs::Storage nuts_bolts::ecs::STORAGE_OF<nuts_bolts::test::Stunned> =
    nuts_bolts::ecs::Storage::Sparse;
