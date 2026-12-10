#pragma once

// Shared test component types. Keeping them in one header keeps the kStorageOf
// specialization consistent across translation units (ODR). Stunned exercises the
// kStorageOf fallback; Poisoned exercises the preferred in-type kStorage trait.

#include "ecs/component.hpp"

namespace po::test {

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
    static constexpr po::ecs::Storage kStorage = po::ecs::Storage::Sparse;
    float dps;
};

} // namespace po::test

template <>
inline constexpr po::ecs::Storage po::ecs::kStorageOf<po::test::Stunned> = po::ecs::Storage::Sparse;
