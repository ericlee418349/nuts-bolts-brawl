#include "blueprint/blueprint_code.hpp"

#include <array>
#include <vector>

namespace nuts_bolts::game {

namespace {

constexpr u32 kVersion = 1;
constexpr u32 kVersionBits = 3;
constexpr u32 kCountBits = 5;
constexpr u32 kTypeBits = 4;
constexpr u32 kParentBits = 5;
constexpr u32 kSocketBits = 3;
constexpr u32 kBindBits = 2;
constexpr u32 kChecksumBits = 10;
constexpr u32 kCharBits = 5;
constexpr u32 kGroup = 4; // characters between dashes
constexpr std::string_view kPrefix = "NB-";
constexpr std::string_view kAlphabet = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

static_assert(kMaxParts < (1u << kCountBits));
static_assert(kMaxParts + 1u < (1u << kParentBits));
static_assert(kMaxSockets <= (1u << kSocketBits));
static_assert(kPartTypeCount <= (1u << kTypeBits));

struct BitWriter {
    std::vector<u8> bits;
    void put(u32 value, u32 count) {
        for (u32 i = 0; i < count; ++i) {
            bits.push_back(static_cast<u8>((value >> i) & 1u));
        }
    }
};

struct BitReader {
    const std::vector<u8>& bits;
    std::size_t bitIndex = 0;
    bool isOk = true;
    u32 get(u32 count) {
        u32 value = 0;
        for (u32 i = 0; i < count; ++i) {
            if (bitIndex >= bits.size()) {
                isOk = false;
                return 0;
            }
            value |= static_cast<u32>(bits[bitIndex++]) << i;
        }
        return value;
    }
};

// FNV-1a over the bits, folded to kChecksumBits: catches a mistyped or missing character.
u32 computeChecksum(const std::vector<u8>& bits, std::size_t count) {
    u32 h = 2166136261u;
    for (std::size_t i = 0; i < count; ++i) {
        h = (h ^ bits[i]) * 16777619u;
    }
    return (h ^ (h >> kChecksumBits) ^ (h >> (2u * kChecksumBits))) & ((1u << kChecksumBits) - 1u);
}

u32 encodeBinding(i8 b) {
    return b > 0 ? 1u : (b < 0 ? 2u : 0u);
}

// Crockford base32 value of c, or -1.
int decodeChar(char c) {
    if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - 'a' + 'A');
    }
    if (c == 'O') {
        c = '0';
    } else if (c == 'I' || c == 'L') {
        c = '1';
    }
    const std::size_t bitIndex = kAlphabet.find(c);
    return bitIndex == std::string_view::npos ? -1 : static_cast<int>(bitIndex);
}

bool isSkippable(char c) {
    return c == '-' || c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

} // namespace

std::string encodeBlueprint(const Blueprint& bp) {
    BitWriter w;
    w.put(kVersion, kVersionBits);
    w.put(bp.count, kCountBits);
    for (u32 i = 0; i < bp.count && i < kMaxParts; ++i) {
        const PartNode& n = bp.nodes[i];
        w.put(static_cast<u32>(n.type), kTypeBits);
        w.put(static_cast<u32>(n.parent + 1), kParentBits);
        w.put(n.socket, kSocketBits);
        for (const i8 b : n.bind) {
            w.put(encodeBinding(b), kBindBits);
        }
    }
    w.put(computeChecksum(w.bits, w.bits.size()), kChecksumBits);
    while (w.bits.size() % kCharBits != 0) {
        w.bits.push_back(0);
    }
    std::string out(kPrefix);
    const std::size_t chars = w.bits.size() / kCharBits;
    for (std::size_t c = 0; c < chars; ++c) {
        u32 v = 0;
        for (u32 b = 0; b < kCharBits; ++b) {
            v |= static_cast<u32>(w.bits[c * kCharBits + b]) << b;
        }
        if (c > 0 && c % kGroup == 0) {
            out.push_back('-');
        }
        out.push_back(kAlphabet[v]);
    }
    return out;
}

DecodedBlueprint decodeBlueprint(std::string_view code, u32 maxParts) {
    DecodedBlueprint out;
    // The prefix is optional when pasting: "NB" (or the older "PO") and anything that is not a
    // code character go. Data groups are four characters, so a two-letter first group is a prefix.
    std::size_t start = 0;
    while (start < code.size() && isSkippable(code[start])) {
        ++start;
    }
    const auto isPrefix = [&](char a, char b) {
        const auto upper = [](char c) {
            return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
        };
        return upper(code[start]) == a && upper(code[start + 1]) == b;
    };
    if (code.size() - start >= 2 && (isPrefix('N', 'B') || isPrefix('P', 'O')) &&
        (code.size() - start == 2 || isSkippable(code[start + 2]))) {
        start += 2;
    }
    std::vector<u8> bits;
    for (std::size_t i = start; i < code.size(); ++i) {
        if (isSkippable(code[i])) {
            continue;
        }
        const int v = decodeChar(code[i]);
        if (v < 0) {
            out.error = CodeError::BadCharacter;
            return out;
        }
        for (u32 b = 0; b < kCharBits; ++b) {
            bits.push_back(static_cast<u8>((static_cast<u32>(v) >> b) & 1u));
        }
    }
    if (bits.empty()) {
        out.error = CodeError::Empty;
        return out;
    }
    BitReader r{bits};
    const u32 version = r.get(kVersionBits);
    const u32 count = r.get(kCountBits);
    if (!r.isOk) {
        out.error = CodeError::TooShort;
        return out;
    }
    const std::size_t payload = kVersionBits + kCountBits +
                                static_cast<std::size_t>(count) *
                                    (kTypeBits + kParentBits + kSocketBits + kActionButtonCount * kBindBits);
    if (bits.size() < payload + kChecksumBits) {
        out.error = CodeError::TooShort;
        return out;
    }
    r.bitIndex = payload;
    if (r.get(kChecksumBits) != computeChecksum(bits, payload)) {
        out.error = CodeError::BadChecksum;
        return out;
    }
    for (std::size_t i = r.bitIndex; i < bits.size(); ++i) {
        if (bits[i] != 0 || i - r.bitIndex >= kCharBits) { // only the padding of the last character
            out.error = CodeError::BadChecksum;
            return out;
        }
    }
    if (version != kVersion) {
        out.error = version > kVersion ? CodeError::NewerVersion : CodeError::BadDesign;
        return out;
    }
    if (count > kMaxParts) {
        out.error = CodeError::BadDesign;
        return out;
    }
    Blueprint bp;
    bp.count = static_cast<u8>(count);
    r.bitIndex = kVersionBits + kCountBits;
    for (u32 i = 0; i < count; ++i) {
        PartNode& n = bp.nodes[i];
        n.type = static_cast<PartType>(r.get(kTypeBits));
        n.parent = static_cast<i8>(static_cast<i32>(r.get(kParentBits)) - 1);
        n.socket = static_cast<u8>(r.get(kSocketBits));
        n.flags = 0;
        for (i8& b : n.bind) {
            const u32 v = r.get(kBindBits);
            if (v == 3u) {
                out.error = CodeError::BadDesign;
                return out;
            }
            b = v == 1u ? i8{1} : (v == 2u ? i8{-1} : i8{0});
        }
    }
    if (!isValidBlueprint(bp, maxParts)) {
        out.error = CodeError::BadDesign;
        return out;
    }
    // Only bindings the bench itself can make: none on parts without a drive, and reversed
    // only on parts that turn both ways.
    for (u32 i = 0; i < bp.count; ++i) {
        const PartGeometry& g = getPartGeometry(bp.nodes[i].type);
        for (const i8 b : bp.nodes[i].bind) {
            if ((b != 0 && g.drive == DriveType::None) || (b < 0 && !g.isPolar)) {
                out.error = CodeError::BadDesign;
                return out;
            }
        }
    }
    out.design = bp;
    out.error = CodeError::None;
    return out;
}

} // namespace nuts_bolts::game
