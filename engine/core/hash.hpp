#pragma once

#include <bit>
#include <cstddef>
#include <cstring>
#include <type_traits>

#include "core/types.hpp"

namespace nuts_bolts {

// 64-bit FNV-1a hasher used for simulation state hashing.
class Fnv1a64 {
public:
    u64 state = 0xcbf29ce484222325ULL;

    void addBytes(const void* data, std::size_t size) {
        const auto* p = static_cast<const unsigned char*>(data);
        for (std::size_t i = 0; i < size; ++i) {
            state ^= static_cast<u64>(p[i]);
            state *= 0x100000001b3ULL;
        }
    }

    // Hashes the object representation of a trivially copyable value.
    // Floating-point values are hashed via their bit pattern after normalising -0 to +0.
    // Other types hash their raw object bytes, so they must have no padding bytes
    // (enforced via std::has_unique_object_representations_v): structs with padding
    // would hash indeterminate bytes and break determinism. Hash such structs field by field.
    template <class T>
    void addValue(const T& v) {
        static_assert(std::is_trivially_copyable_v<T>, "Fnv1a64::value requires a trivially copyable type");
        if constexpr (std::is_same_v<T, f32>) {
            const f32 n = (v == 0.0f) ? 0.0f : v;
            const u32 bits = std::bit_cast<u32>(n);
            addBytes(&bits, sizeof bits);
        } else if constexpr (std::is_same_v<T, f64>) {
            const f64 n = (v == 0.0) ? 0.0 : v;
            const u64 bits = std::bit_cast<u64>(n);
            addBytes(&bits, sizeof bits);
        } else {
            static_assert(
                std::has_unique_object_representations_v<T>,
                "Fnv1a64::value: type has padding or non-unique representation; hash fields individually");
            addBytes(&v, sizeof(T));
        }
    }

    u64 digest() const { return state; }
};

} // namespace nuts_bolts
