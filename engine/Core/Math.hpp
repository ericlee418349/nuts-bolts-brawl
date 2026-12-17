#pragma once

#include "Core/Types.hpp"

namespace nuts_bolts {

// Plain 2D vector. Behaviour lives in the free functions below (found through ADL), so the
// type stays an aggregate: Vec2{1, 2}, trivially copyable, 8 bytes.
struct Vec2 {
    f32 x = 0.0f;
    f32 y = 0.0f;

    friend constexpr bool operator==(Vec2, Vec2) = default;
};

constexpr Vec2 operator+(Vec2 a, Vec2 b) {
    return {a.x + b.x, a.y + b.y};
}
constexpr Vec2 operator-(Vec2 a, Vec2 b) {
    return {a.x - b.x, a.y - b.y};
}
constexpr Vec2 operator*(Vec2 v, f32 s) {
    return {v.x * s, v.y * s};
}
constexpr Vec2 operator*(f32 s, Vec2 v) {
    return v * s;
}
constexpr Vec2& operator+=(Vec2& a, Vec2 b) {
    a.x += b.x;
    a.y += b.y;
    return a;
}

constexpr f32 Dot(Vec2 a, Vec2 b) {
    return a.x * b.x + a.y * b.y;
}
constexpr f32 LengthSq(Vec2 v) {
    return Dot(v, v);
}

// Wraps v into [lo, hi) by adding or subtracting the span (hi - lo) once. Assumes v is less
// than one span outside the range, which holds for per-tick movement. Exact float arithmetic
// keeps the result deterministic.
constexpr f32 Wrap(f32 v, f32 lo, f32 hi) {
    const f32 span = hi - lo;
    if (v >= hi) return v - span;
    if (v < lo) return v + span;
    return v;
}

} // namespace nuts_bolts
