#pragma once

#include "core/assert.hpp"
#include "core/types.hpp"

namespace nuts_bolts {

// PCG32 (XSH-RR 64/32), following the reference pcg32_srandom_r / pcg32_random_r.
// Deterministic across platforms; use this instead of std::rand or <random> distributions.
class Pcg32 {
public:
    Pcg32(u64 seed, u64 stream) {
        state_ = 0u;
        inc_ = (stream << 1u) | 1u;
        step();
        state_ += seed;
        step();
    }

    u32 next() {
        const u64 old = state_;
        step();
        const u32 xorShifted = static_cast<u32>(((old >> 18u) ^ old) >> 27u);
        const u32 rot = static_cast<u32>(old >> 59u);
        return (xorShifted >> rot) | (xorShifted << ((0u - rot) & 31u));
    }

    // Uniform float in [0, 1) with 24 bits of resolution.
    f32 nextFloat01() { return static_cast<f32>(next() >> 8u) * 0x1p-24f; }

    // Unbiased uniform integer in [0, bound) using rejection sampling. bound must be > 0.
    u32 nextBelow(u32 bound) {
        NUTS_BOLTS_ASSERT(bound > 0u, "Pcg32::nextBelow bound must be > 0");
        if (bound == 0u) return 0u;
        const u32 threshold = (0u - bound) % bound;
        for (;;) {
            const u32 r = next();
            if (r >= threshold) return r % bound;
        }
    }

    // Uniform float in [lo, hi]. The underlying draw is in [0, 1), but lo + (hi - lo) * t
    // can round up to exactly hi, so callers must not rely on hi being excluded.
    f32 nextInRange(f32 lo, f32 hi) { return lo + (hi - lo) * nextFloat01(); }

private:
    void step() { state_ = state_ * 6364136223846793005ULL + inc_; }

    u64 state_;
    u64 inc_;
};

} // namespace nuts_bolts
