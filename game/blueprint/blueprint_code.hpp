#pragma once

#include <string>
#include <string_view>

#include "blueprint/blueprint.hpp"

namespace prosthetic::game {

// Blueprint codes: a design as a short text to copy, paste and share, e.g. "PO-1A2B-3C4D-...".
//
// Bits, least significant first: a 3-bit format version and a 5-bit part count, then per part
// its type (4 bits), parent + 1 (5), socket (3) and the four key bindings (2 bits each: off,
// on, reversed), then a 10-bit checksum of everything before it. Written in Crockford base32
// (no I, L, O or U; reading forgives case, I/L for 1 and O for 0) in groups of four.
// Picked-up flags are not part of a code: a shared design is bought in full.

enum class CodeError : u8 { None, Empty, BadCharacter, TooShort, BadChecksum, NewerVersion, BadDesign };

struct DecodedBlueprint {
    Blueprint design{};
    CodeError error = CodeError::Empty;
};

std::string encodeBlueprint(const Blueprint& bp);
// Reads a code; anything but CodeError::None leaves design empty. maxParts: the tuning's limit.
DecodedBlueprint decodeBlueprint(std::string_view code, u32 maxParts);

} // namespace prosthetic::game
