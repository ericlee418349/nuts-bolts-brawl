#pragma once

// Shared test component types. Keeping them in one header keeps the kStorageOf
// specialization consistent across translation units (ODR).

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

} // namespace po::test

template <>
inline constexpr po::ecs::Storage po::ecs::kStorageOf<po::test::Stunned> = po::ecs::Storage::Sparse;
