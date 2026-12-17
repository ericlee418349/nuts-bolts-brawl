#include "batch/random_blueprint.hpp"

#include <array>

#include "parts/part_catalog.hpp"

namespace nuts_bolts::game {

namespace {

constexpr u32 MAX_PARTS_PER_KEY = 3; // sensible: no key drives more than this many parts

// Relative chances of each part type for a sensible build (PartType order).
constexpr std::array<u32, PART_TYPE_COUNT> SENSIBLE_WEIGHTS{2, 3, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1};

PartType PickType(Pcg32& rng, BlueprintStyle style) {
    if (style == BlueprintStyle::Wild) {
        return static_cast<PartType>(rng.NextBelow(PART_TYPE_COUNT));
    }
    u32 total = 0;
    for (const u32 w : SENSIBLE_WEIGHTS) {
        total += w;
    }
    u32 roll = rng.NextBelow(total);
    for (u32 i = 0; i < PART_TYPE_COUNT; ++i) {
        if (roll < SENSIBLE_WEIGHTS[i]) {
            return static_cast<PartType>(i);
        }
        roll -= SENSIBLE_WEIGHTS[i];
    }
    return PartType::Wheel;
}

bool CanFit(const Blueprint& bp, PartType type, const Tuning& t) {
    return ComputeTotalCost(bp, t) + GetPartStats(t, type).cost <= t.budget.initial + 1e-4f;
}

u32 CountPartsOnKey(const Blueprint& bp, u32 key) {
    u32 n = 0;
    for (u32 i = 0; i < bp.count; ++i) {
        n += bp.nodes[i].bind[key] != 0 ? 1u : 0u;
    }
    return n;
}

// Adds a part of the given type at a random free socket. Returns the node or NO_NODE.
i32 PlaceRandomly(Blueprint& bp, Pcg32& rng, PartType type) {
    const SlotList slots = ListSlots(bp);
    if (slots.count == 0) {
        return NO_NODE;
    }
    const u32 start = rng.NextBelow(slots.count);
    for (u32 i = 0; i < slots.count; ++i) {
        const Slot& s = slots.slots[(start + i) % slots.count];
        i32 node = NO_NODE;
        if (AddPart(bp, s.parent, s.socket, type, &node) == EditResult::Ok) {
            return node;
        }
    }
    return NO_NODE;
}

void BindWild(Blueprint& bp, Pcg32& rng, i32 node) {
    for (u32 k = 0; k < ACTION_BUTTON_COUNT; ++k) {
        const u32 roll = rng.NextBelow(10);
        bp.nodes[static_cast<u32>(node)].bind[k] = static_cast<i8>(roll < 6 ? 0 : (roll < 8 ? 1 : -1));
    }
}

void BindSensible(Blueprint& bp, Pcg32& rng, i32 node, i32 preferredKey = -1) {
    PartNode& n = bp.nodes[static_cast<u32>(node)];
    n.bind = {};
    if (!IsActuated(n.type)) {
        return;
    }
    const u32 first = preferredKey >= 0 ? static_cast<u32>(preferredKey) : rng.NextBelow(ACTION_BUTTON_COUNT);
    for (u32 i = 0; i < ACTION_BUTTON_COUNT; ++i) {
        const u32 key = (first + i) % ACTION_BUTTON_COUNT;
        if (CountPartsOnKey(bp, key) < MAX_PARTS_PER_KEY) {
            n.bind[key] = rng.NextBelow(4) == 0 ? -1 : 1;
            return;
        }
    }
}

// A way to move: two wheels on one key, or (sometimes) two legs that swing in turn.
void AddLocomotion(Blueprint& bp, Pcg32& rng, const Tuning& t) {
    const bool hasLegs = rng.NextBelow(10) < 3;
    const PartType type = hasLegs ? PartType::Arm : PartType::Wheel;
    const u32 key = rng.NextBelow(ACTION_BUTTON_COUNT);
    for (const u32 socket : {5u, 7u}) {
        i32 node = NO_NODE;
        if (!CanFit(bp, type, t) || AddPart(bp, CORE_PARENT, socket, type, &node) != EditResult::Ok) {
            return;
        }
        bp.nodes[static_cast<u32>(node)].bind = {};
        bp.nodes[static_cast<u32>(node)].bind[key] = static_cast<i8>(hasLegs && socket == 7u ? -1 : 1);
    }
}

} // namespace

Blueprint CreateRandomBlueprint(Pcg32& rng, BlueprintStyle style, const Tuning& t) {
    Blueprint bp;
    const bool isSensible = style == BlueprintStyle::Sensible;
    const u32 target = isSensible ? 2 + rng.NextBelow(5) : rng.NextBelow(MAX_PARTS / 2 + 1);
    if (isSensible) {
        AddLocomotion(bp, rng, t);
    }
    for (u32 attempt = 0; attempt < 48 && bp.count < target; ++attempt) {
        const PartType type = PickType(rng, style);
        if (!CanFit(bp, type, t)) {
            continue;
        }
        const i32 node = PlaceRandomly(bp, rng, type);
        if (node == NO_NODE) {
            continue;
        }
        if (isSensible) {
            BindSensible(bp, rng, node);
        } else {
            BindWild(bp, rng, node);
        }
    }
    return bp;
}

} // namespace nuts_bolts::game
