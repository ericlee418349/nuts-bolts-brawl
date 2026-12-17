#pragma once

#include <string_view>

#include "core/types.hpp"

namespace nuts_bolts::game {

inline constexpr char32_t REPLACEMENT_CHARACTER = 0xFFFD;

// Decodes the code point at the front of a non-empty UTF-8 string and removes its bytes. A
// byte that does not start a complete sequence becomes U+FFFD and only that byte is removed,
// so a broken string still draws everything after the damage.
constexpr char32_t ReadNextCodepoint(std::string_view& s) {
    const auto byte = [&](std::size_t i) { return static_cast<u32>(static_cast<unsigned char>(s[i])); };
    const u32 lead = byte(0);
    if (lead < 0x80u) {
        s.remove_prefix(1);
        return static_cast<char32_t>(lead);
    }
    u32 continuation = 0;
    u32 cp = 0;
    if ((lead & 0xE0u) == 0xC0u) {
        continuation = 1;
        cp = lead & 0x1Fu;
    } else if ((lead & 0xF0u) == 0xE0u) {
        continuation = 2;
        cp = lead & 0x0Fu;
    } else if ((lead & 0xF8u) == 0xF0u) {
        continuation = 3;
        cp = lead & 0x07u;
    } else {
        s.remove_prefix(1);
        return REPLACEMENT_CHARACTER;
    }
    if (s.size() <= continuation) {
        s.remove_prefix(1);
        return REPLACEMENT_CHARACTER;
    }
    for (u32 i = 1; i <= continuation; ++i) {
        const u32 b = byte(i);
        if ((b & 0xC0u) != 0x80u) {
            s.remove_prefix(1);
            return REPLACEMENT_CHARACTER;
        }
        cp = (cp << 6u) | (b & 0x3Fu);
    }
    s.remove_prefix(continuation + 1);
    return static_cast<char32_t>(cp);
}

} // namespace nuts_bolts::game
