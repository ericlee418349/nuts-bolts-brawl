#pragma once

// Shared test component types. Keeping them in one header keeps the kStorageOf
// specialization consistent across translation units (ODR). Stunned exercises the
// kStorageOf fallback; Poisoned exercises the preferred in-type kStorage trait.

#include "ecs/component.hpp"

namespace prosthetic::test {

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
    static constexpr prosthetic::ecs::Storage kStorage = prosthetic::ecs::Storage::Sparse;
    float dps;
};

} // namespace prosthetic::test

template <>
inline constexpr prosthetic::ecs::Storage prosthetic::ecs::kStorageOf<prosthetic::test::Stunned> =
    prosthetic::ecs::Storage::Sparse;
