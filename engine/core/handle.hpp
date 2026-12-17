#pragma once

#include "core/types.hpp"

namespace nuts_bolts {

// Generational handle: 20-bit index + 12-bit generation. bits == 0 is the null handle,
// so valid generations start at 1.
template <class Tag>
struct Handle {
    static constexpr u32 kIndexBits = 20;
    static constexpr u32 kGenerationBits = 12;
    static constexpr u32 kMaxIndex = (1u << kIndexBits) - 1;
    static constexpr u32 kMaxGeneration = (1u << kGenerationBits) - 1;

    u32 bits = 0;

    static constexpr Handle make(u32 index, u32 generation) {
        return Handle{(generation << kIndexBits) | (index & kMaxIndex)};
    }
    constexpr u32 index() const { return bits & kMaxIndex; }
    constexpr u32 generation() const { return bits >> kIndexBits; }
    constexpr bool isNull() const { return bits == 0; }

    friend constexpr bool operator==(Handle, Handle) = default;
};

// Cycles 1..4095, skipping 0.
constexpr u32 getNextGeneration(u32 g) {
    return g >= Handle<void>::kMaxGeneration ? 1u : g + 1u;
}

} // namespace nuts_bolts
