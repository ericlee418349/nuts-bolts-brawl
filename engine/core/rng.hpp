#pragma once

#include "core/assert.hpp"
#include "core/types.hpp"

namespace nuts_bolts {

// PCG32 (XSH-RR 64/32), following the reference pcg32_srandom_r / pcg32_random_r.
// Deterministic across platforms; use this instead of std::rand or <random> distributions.
class Pcg32 {
public:
    Pcg32(u64 seed, u64 stream) {
        _state = 0u;
        _inc = (stream << 1u) | 1u;
        Step();
        _state += seed;
        Step();
    }

    u32 Next() {
        const u64 old = _state;
        Step();
        const u32 xorShifted = static_cast<u32>(((old >> 18u) ^ old) >> 27u);
        const u32 rot = static_cast<u32>(old >> 59u);
        return (xorShifted >> rot) | (xorShifted << ((0u - rot) & 31u));
    }

    // Uniform float in [0, 1) with 24 bits of resolution.
    f32 NextFloat01() { return static_cast<f32>(Next() >> 8u) * 0x1p-24f; }

    // Unbiased uniform integer in [0, bound) using rejection sampling. bound must be > 0.
    u32 NextBelow(u32 bound) {
        NUTS_BOLTS_ASSERT(bound > 0u, "Pcg32::nextBelow bound must be > 0");
        if (bound == 0u) return 0u;
        const u32 threshold = (0u - bound) % bound;
        for (;;) {
            const u32 r = Next();
            if (r >= threshold) return r % bound;
        }
    }

    // Uniform float in [lo, hi]. The underlying draw is in [0, 1), but lo + (hi - lo) * t
    // can round up to exactly hi, so callers must not rely on hi being excluded.
    f32 NextInRange(f32 lo, f32 hi) { return lo + (hi - lo) * NextFloat01(); }

private:
    void Step() { _state = _state * 6364136223846793005ULL + _inc; }

    u64 _state;
    u64 _inc;
};

} // namespace nuts_bolts
