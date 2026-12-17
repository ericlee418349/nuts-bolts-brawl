#include "Blueprint/Blueprint.hpp"

#include "Core/Assert.hpp"

namespace nuts_bolts::game {

u32 GetSocketCount(const Blueprint& bp, i32 parent) {
    if (parent == CORE_PARENT) {
        return CORE_SOCKETS;
    }
    NUTS_BOLTS_ASSERT(parent >= 0 && parent < bp.count, "node index out of range");
    return GetPartGeometry(bp.nodes[static_cast<u32>(parent)].type).socketCount;
}

i32 FindChildAt(const Blueprint& bp, i32 parent, u32 socket) {
    for (u32 i = 0; i < bp.count; ++i) {
        if (bp.nodes[i].parent == parent && bp.nodes[i].socket == socket) {
            return static_cast<i32>(i);
        }
    }
    return NO_NODE;
}

bool IsInSubtree(const Blueprint& bp, i32 node, i32 root) {
    // Parents come before children, so walking up ends at the core.
    for (i32 n = node; n != CORE_PARENT; n = bp.nodes[static_cast<u32>(n)].parent) {
        if (n == root) {
            return true;
        }
    }
    return false;
}

EditResult AddPart(Blueprint& bp, i32 parent, u32 socket, PartType type, i32* outIndex) {
    if (parent != CORE_PARENT && (parent < 0 || parent >= bp.count)) {
        return EditResult::NoSuchSocket;
    }
    if (socket >= GetSocketCount(bp, parent)) {
        return EditResult::NoSuchSocket;
    }
    if (FindChildAt(bp, parent, socket) != NO_NODE) {
        return EditResult::SocketTaken;
    }
    if (bp.count >= MAX_PARTS) {
        return EditResult::Full;
    }
    const u32 index = bp.count++;
    bp.nodes[index] = PartNode{type, static_cast<i8>(parent), static_cast<u8>(socket), 0, {}};
    if (outIndex != nullptr) {
        *outIndex = static_cast<i32>(index);
    }
    return EditResult::Ok;
}

void RemoveSubtree(Blueprint& bp, i32 node, Blueprint* extracted, NodeRemap* remap) {
    NUTS_BOLTS_ASSERT(node >= 0 && node < bp.count, "node index out of range");
    NodeRemap keep{};
    NodeRemap moved{};
    keep.fill(static_cast<i8>(NO_NODE));
    moved.fill(static_cast<i8>(NO_NODE));
    Blueprint rest;
    Blueprint sub;
    for (u32 i = 0; i < bp.count; ++i) {
        PartNode n = bp.nodes[i];
        if (IsInSubtree(bp, static_cast<i32>(i), node)) {
            n.parent = static_cast<i32>(i) == node ? CORE_PARENT : moved[static_cast<u32>(n.parent)];
            moved[i] = static_cast<i8>(sub.count);
            sub.nodes[sub.count++] = n;
        } else {
            n.parent = n.parent == CORE_PARENT ? CORE_PARENT : keep[static_cast<u32>(n.parent)];
            keep[i] = static_cast<i8>(rest.count);
            rest.nodes[rest.count++] = n;
        }
    }
    bp = rest;
    if (extracted != nullptr) {
        *extracted = sub;
    }
    if (remap != nullptr) {
        *remap = keep;
    }
}

EditResult GraftSubtree(Blueprint& bp, i32 parent, u32 socket, const Blueprint& sub, i32* outIndex) {
    NUTS_BOLTS_ASSERT(sub.count > 0 && sub.nodes[0].parent == CORE_PARENT, "sub must be rooted at node 0");
    if (parent != CORE_PARENT && (parent < 0 || parent >= bp.count)) {
        return EditResult::NoSuchSocket;
    }
    if (socket >= GetSocketCount(bp, parent)) {
        return EditResult::NoSuchSocket;
    }
    if (FindChildAt(bp, parent, socket) != NO_NODE) {
        return EditResult::SocketTaken;
    }
    if (bp.count + sub.count > MAX_PARTS) {
        return EditResult::Full;
    }
    const u32 base = bp.count;
    for (u32 i = 0; i < sub.count; ++i) {
        PartNode n = sub.nodes[i];
        if (i == 0) {
            n.parent = static_cast<i8>(parent);
            n.socket = static_cast<u8>(socket);
        } else {
            n.parent = static_cast<i8>(static_cast<u32>(n.parent) + base);
        }
        bp.nodes[bp.count++] = n;
    }
    if (outIndex != nullptr) {
        *outIndex = static_cast<i32>(base);
    }
    return EditResult::Ok;
}

void ReplacePart(Blueprint& bp, i32 node, PartType type, u32* droppedParts, f32* droppedCost,
                 const Tuning* tuning) {
    NUTS_BOLTS_ASSERT(node >= 0 && node < bp.count, "node index out of range");
    const u32 sockets = GetPartGeometry(type).socketCount;
    // Remove children on sockets the new type lacks, highest index first so lower indices
    // (including node itself, which precedes its children) stay valid.
    for (i32 i = static_cast<i32>(bp.count) - 1; i > node; --i) {
        if (i < bp.count && bp.nodes[static_cast<u32>(i)].parent == node &&
            bp.nodes[static_cast<u32>(i)].socket >= sockets) {
            Blueprint removed;
            RemoveSubtree(bp, i, &removed, nullptr);
            if (droppedParts != nullptr) {
                *droppedParts += removed.count;
            }
            if (droppedCost != nullptr && tuning != nullptr) {
                *droppedCost += ComputeTotalCost(removed, *tuning);
            }
        }
    }
    PartNode& n = bp.nodes[static_cast<u32>(node)];
    n.type = type;
    n.flags = 0;
    const PartGeometry& g = GetPartGeometry(type);
    for (i8& b : n.bind) {
        if (g.drive == DriveType::None) {
            b = 0;
        } else if (!g.isPolar && b != 0) {
            b = 1;
        }
    }
}

void CycleBinding(PartNode& node, u32 key) {
    const PartGeometry& g = GetPartGeometry(node.type);
    if (g.drive == DriveType::None || key >= ACTION_BUTTON_COUNT) {
        return;
    }
    i8& b = node.bind[key];
    if (g.isPolar) {
        b = b == 0 ? i8{1} : (b == 1 ? i8{-1} : i8{0});
    } else {
        b = b == 0 ? i8{1} : i8{0};
    }
}

bool HasBinding(const PartNode& node) {
    for (i8 b : node.bind) {
        if (b != 0) {
            return true;
        }
    }
    return false;
}

u32 FindLeastUsedKey(const Blueprint& bp) {
    std::array<u32, ACTION_BUTTON_COUNT> uses{};
    for (u32 i = 0; i < bp.count; ++i) {
        for (u32 k = 0; k < ACTION_BUTTON_COUNT; ++k) {
            uses[k] += bp.nodes[i].bind[k] != 0 ? 1u : 0u;
        }
    }
    u32 best = 0;
    for (u32 k = 1; k < ACTION_BUTTON_COUNT; ++k) {
        if (uses[k] < uses[best]) {
            best = k;
        }
    }
    return best;
}

void MarkPartsFree(Blueprint& bp) {
    for (u32 i = 0; i < bp.count; ++i) {
        bp.nodes[i].flags |= NODE_FREE;
    }
}

f32 ComputeTotalCost(const Blueprint& bp, const Tuning& t) {
    f32 cost = 0.0f;
    for (u32 i = 0; i < bp.count; ++i) {
        if ((bp.nodes[i].flags & NODE_FREE) == 0) {
            cost += GetPartStats(t, bp.nodes[i].type).cost;
        }
    }
    return cost;
}

u32 CountPaidParts(const Blueprint& bp, PartType type) {
    u32 n = 0;
    for (u32 i = 0; i < bp.count; ++i) {
        n += bp.nodes[i].type == type && (bp.nodes[i].flags & NODE_FREE) == 0 ? 1u : 0u;
    }
    return n;
}

f32 ComputeCouponDiscount(const Blueprint& bp, const Tuning& t, const Coupon& coupon) {
    if (coupon.type >= PartType::Count || CountPaidParts(bp, coupon.type) <= coupon.owned) {
        return 0.0f;
    }
    return GetPartStats(t, coupon.type).cost * t.market.discount;
}

namespace {

void AppendSlots(const Blueprint& bp, i32 parent, u8 depth, SlotList& out) {
    const u32 sockets = GetSocketCount(bp, parent);
    for (u32 s = 0; s < sockets; ++s) {
        out.slots[out.count++] = Slot{static_cast<i8>(parent), static_cast<u8>(s), depth};
        const i32 child = FindChildAt(bp, parent, s);
        if (child != NO_NODE) {
            AppendSlots(bp, child, static_cast<u8>(depth + 1), out);
        }
    }
}

} // namespace

SlotList ListSlots(const Blueprint& bp) {
    SlotList out;
    AppendSlots(bp, CORE_PARENT, 0, out);
    return out;
}

bool IsValidBlueprint(const Blueprint& bp, u32 maxParts) {
    if (bp.count > maxParts || bp.count > MAX_PARTS) {
        return false;
    }
    for (u32 i = 0; i < bp.count; ++i) {
        const PartNode& n = bp.nodes[i];
        if (n.type >= PartType::Count || n.parent >= static_cast<i32>(i) || n.parent < CORE_PARENT) {
            return false;
        }
        if (n.socket >= GetSocketCount(bp, n.parent) || (n.flags & ~NODE_FLAGS_KNOWN) != 0) {
            return false;
        }
        for (const i8 b : n.bind) {
            if (b < -1 || b > 1) {
                return false;
            }
        }
        for (u32 j = 0; j < i; ++j) {
            if (bp.nodes[j].parent == n.parent && bp.nodes[j].socket == n.socket) {
                return false;
            }
        }
    }
    return true;
}

} // namespace nuts_bolts::game
