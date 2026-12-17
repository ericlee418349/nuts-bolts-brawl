#include "blueprint/blueprint_code.hpp"

#include <array>
#include <vector>

namespace nuts_bolts::game {

namespace {

constexpr u32 VERSION = 1;
constexpr u32 VERSION_BITS = 3;
constexpr u32 COUNT_BITS = 5;
constexpr u32 TYPE_BITS = 4;
constexpr u32 PARENT_BITS = 5;
constexpr u32 SOCKET_BITS = 3;
constexpr u32 BIND_BITS = 2;
constexpr u32 CHECKSUM_BITS = 10;
constexpr u32 CHAR_BITS = 5;
constexpr u32 GROUP = 4; // characters between dashes
constexpr std::string_view PREFIX = "NB-";
constexpr std::string_view ALPHABET = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";

static_assert(MAX_PARTS < (1u << COUNT_BITS));
static_assert(MAX_PARTS + 1u < (1u << PARENT_BITS));
static_assert(MAX_SOCKETS <= (1u << SOCKET_BITS));
static_assert(PART_TYPE_COUNT <= (1u << TYPE_BITS));

struct BitWriter {
    std::vector<u8> bits;
    void Put(u32 value, u32 count) {
        for (u32 i = 0; i < count; ++i) {
            bits.push_back(static_cast<u8>((value >> i) & 1u));
        }
    }
};

struct BitReader {
    const std::vector<u8>& bits;
    std::size_t bitIndex = 0;
    bool isOk = true;
    u32 Get(u32 count) {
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

// FNV-1a over the bits, folded to CHECKSUM_BITS: catches a mistyped or missing character.
u32 ComputeChecksum(const std::vector<u8>& bits, std::size_t count) {
    u32 h = 2166136261u;
    for (std::size_t i = 0; i < count; ++i) {
        h = (h ^ bits[i]) * 16777619u;
    }
    return (h ^ (h >> CHECKSUM_BITS) ^ (h >> (2u * CHECKSUM_BITS))) & ((1u << CHECKSUM_BITS) - 1u);
}

u32 EncodeBinding(i8 b) {
    return b > 0 ? 1u : (b < 0 ? 2u : 0u);
}

// Crockford base32 value of c, or -1.
int DecodeChar(char c) {
    if (c >= 'a' && c <= 'z') {
        c = static_cast<char>(c - 'a' + 'A');
    }
    if (c == 'O') {
        c = '0';
    } else if (c == 'I' || c == 'L') {
        c = '1';
    }
    const std::size_t bitIndex = ALPHABET.find(c);
    return bitIndex == std::string_view::npos ? -1 : static_cast<int>(bitIndex);
}

bool IsSkippable(char c) {
    return c == '-' || c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

} // namespace

std::string EncodeBlueprint(const Blueprint& bp) {
    BitWriter w;
    w.Put(VERSION, VERSION_BITS);
    w.Put(bp.count, COUNT_BITS);
    for (u32 i = 0; i < bp.count && i < MAX_PARTS; ++i) {
        const PartNode& n = bp.nodes[i];
        w.Put(static_cast<u32>(n.type), TYPE_BITS);
        w.Put(static_cast<u32>(n.parent + 1), PARENT_BITS);
        w.Put(n.socket, SOCKET_BITS);
        for (const i8 b : n.bind) {
            w.Put(EncodeBinding(b), BIND_BITS);
        }
    }
    w.Put(ComputeChecksum(w.bits, w.bits.size()), CHECKSUM_BITS);
    while (w.bits.size() % CHAR_BITS != 0) {
        w.bits.push_back(0);
    }
    std::string out(PREFIX);
    const std::size_t chars = w.bits.size() / CHAR_BITS;
    for (std::size_t c = 0; c < chars; ++c) {
        u32 v = 0;
        for (u32 b = 0; b < CHAR_BITS; ++b) {
            v |= static_cast<u32>(w.bits[c * CHAR_BITS + b]) << b;
        }
        if (c > 0 && c % GROUP == 0) {
            out.push_back('-');
        }
        out.push_back(ALPHABET[v]);
    }
    return out;
}

DecodedBlueprint DecodeBlueprint(std::string_view code, u32 maxParts) {
    DecodedBlueprint out;
    // The prefix is optional when pasting: "NB" (or the older "PO") and anything that is not a
    // code character go. Data groups are four characters, so a two-letter first group is a prefix.
    std::size_t start = 0;
    while (start < code.size() && IsSkippable(code[start])) {
        ++start;
    }
    const auto isPrefix = [&](char a, char b) {
        const auto upper = [](char c) {
            return (c >= 'a' && c <= 'z') ? static_cast<char>(c - 'a' + 'A') : c;
        };
        return upper(code[start]) == a && upper(code[start + 1]) == b;
    };
    if (code.size() - start >= 2 && (isPrefix('N', 'B') || isPrefix('P', 'O')) &&
        (code.size() - start == 2 || IsSkippable(code[start + 2]))) {
        start += 2;
    }
    std::vector<u8> bits;
    for (std::size_t i = start; i < code.size(); ++i) {
        if (IsSkippable(code[i])) {
            continue;
        }
        const int v = DecodeChar(code[i]);
        if (v < 0) {
            out.error = CodeError::BadCharacter;
            return out;
        }
        for (u32 b = 0; b < CHAR_BITS; ++b) {
            bits.push_back(static_cast<u8>((static_cast<u32>(v) >> b) & 1u));
        }
    }
    if (bits.empty()) {
        out.error = CodeError::Empty;
        return out;
    }
    BitReader r{bits};
    const u32 version = r.Get(VERSION_BITS);
    const u32 count = r.Get(COUNT_BITS);
    if (!r.isOk) {
        out.error = CodeError::TooShort;
        return out;
    }
    const std::size_t payload = VERSION_BITS + COUNT_BITS +
                                static_cast<std::size_t>(count) *
                                    (TYPE_BITS + PARENT_BITS + SOCKET_BITS + ACTION_BUTTON_COUNT * BIND_BITS);
    if (bits.size() < payload + CHECKSUM_BITS) {
        out.error = CodeError::TooShort;
        return out;
    }
    r.bitIndex = payload;
    if (r.Get(CHECKSUM_BITS) != ComputeChecksum(bits, payload)) {
        out.error = CodeError::BadChecksum;
        return out;
    }
    for (std::size_t i = r.bitIndex; i < bits.size(); ++i) {
        if (bits[i] != 0 || i - r.bitIndex >= CHAR_BITS) { // only the padding of the last character
            out.error = CodeError::BadChecksum;
            return out;
        }
    }
    if (version != VERSION) {
        out.error = version > VERSION ? CodeError::NewerVersion : CodeError::BadDesign;
        return out;
    }
    if (count > MAX_PARTS) {
        out.error = CodeError::BadDesign;
        return out;
    }
    Blueprint bp;
    bp.count = static_cast<u8>(count);
    r.bitIndex = VERSION_BITS + COUNT_BITS;
    for (u32 i = 0; i < count; ++i) {
        PartNode& n = bp.nodes[i];
        n.type = static_cast<PartType>(r.Get(TYPE_BITS));
        n.parent = static_cast<i8>(static_cast<i32>(r.Get(PARENT_BITS)) - 1);
        n.socket = static_cast<u8>(r.Get(SOCKET_BITS));
        n.flags = 0;
        for (i8& b : n.bind) {
            const u32 v = r.Get(BIND_BITS);
            if (v == 3u) {
                out.error = CodeError::BadDesign;
                return out;
            }
            b = v == 1u ? i8{1} : (v == 2u ? i8{-1} : i8{0});
        }
    }
    if (!IsValidBlueprint(bp, maxParts)) {
        out.error = CodeError::BadDesign;
        return out;
    }
    // Only bindings the bench itself can make: none on parts without a drive, and reversed
    // only on parts that turn both ways.
    for (u32 i = 0; i < bp.count; ++i) {
        const PartGeometry& g = GetPartGeometry(bp.nodes[i].type);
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
