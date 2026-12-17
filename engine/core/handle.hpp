#pragma once

#include "core/types.hpp"

namespace nuts_bolts {

// Generational handle: 20-bit index + 12-bit generation. bits == 0 is the null handle,
// so valid generations start at 1.
template <class Tag>
struct Handle {
    static constexpr u32 INDEX_BITS = 20;
    static constexpr u32 GENERATION_BITS = 12;
    static constexpr u32 MAX_INDEX = (1u << INDEX_BITS) - 1;
    static constexpr u32 MAX_GENERATION = (1u << GENERATION_BITS) - 1;

    u32 bits = 0;

    static constexpr Handle Make(u32 index, u32 generation) {
        return Handle{(generation << INDEX_BITS) | (index & MAX_INDEX)};
    }
    constexpr u32 Index() const { return bits & MAX_INDEX; }
    constexpr u32 Generation() const { return bits >> INDEX_BITS; }
    constexpr bool IsNull() const { return bits == 0; }

    friend constexpr bool operator==(Handle, Handle) = default;
};

// Cycles 1..4095, skipping 0.
constexpr u32 GetNextGeneration(u32 g) {
    return g >= Handle<void>::MAX_GENERATION ? 1u : g + 1u;
}

} // namespace nuts_bolts
