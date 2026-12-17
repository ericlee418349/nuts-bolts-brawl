#include "batch/random_blueprint.hpp"

#include <array>

#include "parts/part_catalog.hpp"

namespace nuts_bolts::game {

namespace {

constexpr u32 kMaxPartsPerKey = 3; // sensible: no key drives more than this many parts

// Relative chances of each part type for a sensible build (PartType order).
constexpr std::array<u32, kPartTypeCount> kSensibleWeights{2, 3, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1};

PartType pickType(Pcg32& rng, BlueprintStyle style) {
    if (style == BlueprintStyle::Wild) {
        return static_cast<PartType>(rng.nextBelow(kPartTypeCount));
    }
    u32 total = 0;
    for (const u32 w : kSensibleWeights) {
        total += w;
    }
    u32 roll = rng.nextBelow(total);
    for (u32 i = 0; i < kPartTypeCount; ++i) {
        if (roll < kSensibleWeights[i]) {
            return static_cast<PartType>(i);
        }
        roll -= kSensibleWeights[i];
    }
    return PartType::Wheel;
}

bool canFit(const Blueprint& bp, PartType type, const Tuning& t) {
    return computeTotalCost(bp, t) + getPartStats(t, type).cost <= t.budget.initial + 1e-4f;
}

u32 countPartsOnKey(const Blueprint& bp, u32 key) {
    u32 n = 0;
    for (u32 i = 0; i < bp.count; ++i) {
        n += bp.nodes[i].bind[key] != 0 ? 1u : 0u;
    }
    return n;
}

// Adds a part of the given type at a random free socket. Returns the node or kNoNode.
i32 placeRandomly(Blueprint& bp, Pcg32& rng, PartType type) {
    const SlotList slots = listSlots(bp);
    if (slots.count == 0) {
        return kNoNode;
    }
    const u32 start = rng.nextBelow(slots.count);
    for (u32 i = 0; i < slots.count; ++i) {
        const Slot& s = slots.slots[(start + i) % slots.count];
        i32 node = kNoNode;
        if (addPart(bp, s.parent, s.socket, type, &node) == EditResult::Ok) {
            return node;
        }
    }
    return kNoNode;
}

void bindWild(Blueprint& bp, Pcg32& rng, i32 node) {
    for (u32 k = 0; k < kActionButtonCount; ++k) {
        const u32 roll = rng.nextBelow(10);
        bp.nodes[static_cast<u32>(node)].bind[k] = static_cast<i8>(roll < 6 ? 0 : (roll < 8 ? 1 : -1));
    }
}

void bindSensible(Blueprint& bp, Pcg32& rng, i32 node, i32 preferredKey = -1) {
    PartNode& n = bp.nodes[static_cast<u32>(node)];
    n.bind = {};
    if (!isActuated(n.type)) {
        return;
    }
    const u32 first = preferredKey >= 0 ? static_cast<u32>(preferredKey) : rng.nextBelow(kActionButtonCount);
    for (u32 i = 0; i < kActionButtonCount; ++i) {
        const u32 key = (first + i) % kActionButtonCount;
        if (countPartsOnKey(bp, key) < kMaxPartsPerKey) {
            n.bind[key] = rng.nextBelow(4) == 0 ? -1 : 1;
            return;
        }
    }
}

// A way to move: two wheels on one key, or (sometimes) two legs that swing in turn.
void addLocomotion(Blueprint& bp, Pcg32& rng, const Tuning& t) {
    const bool hasLegs = rng.nextBelow(10) < 3;
    const PartType type = hasLegs ? PartType::Arm : PartType::Wheel;
    const u32 key = rng.nextBelow(kActionButtonCount);
    for (const u32 socket : {5u, 7u}) {
        i32 node = kNoNode;
        if (!canFit(bp, type, t) || addPart(bp, kCoreParent, socket, type, &node) != EditResult::Ok) {
            return;
        }
        bp.nodes[static_cast<u32>(node)].bind = {};
        bp.nodes[static_cast<u32>(node)].bind[key] = static_cast<i8>(hasLegs && socket == 7u ? -1 : 1);
    }
}

} // namespace

Blueprint createRandomBlueprint(Pcg32& rng, BlueprintStyle style, const Tuning& t) {
    Blueprint bp;
    const bool isSensible = style == BlueprintStyle::Sensible;
    const u32 target = isSensible ? 2 + rng.nextBelow(5) : rng.nextBelow(kMaxParts / 2 + 1);
    if (isSensible) {
        addLocomotion(bp, rng, t);
    }
    for (u32 attempt = 0; attempt < 48 && bp.count < target; ++attempt) {
        const PartType type = pickType(rng, style);
        if (!canFit(bp, type, t)) {
            continue;
        }
        const i32 node = placeRandomly(bp, rng, type);
        if (node == kNoNode) {
            continue;
        }
        if (isSensible) {
            bindSensible(bp, rng, node);
        } else {
            bindWild(bp, rng, node);
        }
    }
    return bp;
}

} // namespace nuts_bolts::game
