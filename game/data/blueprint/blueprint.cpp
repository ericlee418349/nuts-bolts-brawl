#include "blueprint/blueprint.hpp"

#include "core/assert.hpp"

namespace nuts_bolts::game {

u32 getSocketCount(const Blueprint& bp, i32 parent) {
    if (parent == kCoreParent) {
        return kCoreSockets;
    }
    NUTS_BOLTS_ASSERT(parent >= 0 && parent < bp.count, "node index out of range");
    return getPartGeometry(bp.nodes[static_cast<u32>(parent)].type).socketCount;
}

i32 findChildAt(const Blueprint& bp, i32 parent, u32 socket) {
    for (u32 i = 0; i < bp.count; ++i) {
        if (bp.nodes[i].parent == parent && bp.nodes[i].socket == socket) {
            return static_cast<i32>(i);
        }
    }
    return kNoNode;
}

bool isInSubtree(const Blueprint& bp, i32 node, i32 root) {
    // Parents come before children, so walking up ends at the core.
    for (i32 n = node; n != kCoreParent; n = bp.nodes[static_cast<u32>(n)].parent) {
        if (n == root) {
            return true;
        }
    }
    return false;
}

EditResult addPart(Blueprint& bp, i32 parent, u32 socket, PartType type, i32* outIndex) {
    if (parent != kCoreParent && (parent < 0 || parent >= bp.count)) {
        return EditResult::NoSuchSocket;
    }
    if (socket >= getSocketCount(bp, parent)) {
        return EditResult::NoSuchSocket;
    }
    if (findChildAt(bp, parent, socket) != kNoNode) {
        return EditResult::SocketTaken;
    }
    if (bp.count >= kMaxParts) {
        return EditResult::Full;
    }
    const u32 index = bp.count++;
    bp.nodes[index] = PartNode{type, static_cast<i8>(parent), static_cast<u8>(socket), 0, {}};
    if (outIndex != nullptr) {
        *outIndex = static_cast<i32>(index);
    }
    return EditResult::Ok;
}

void removeSubtree(Blueprint& bp, i32 node, Blueprint* extracted, NodeRemap* remap) {
    NUTS_BOLTS_ASSERT(node >= 0 && node < bp.count, "node index out of range");
    NodeRemap keep{};
    NodeRemap moved{};
    keep.fill(static_cast<i8>(kNoNode));
    moved.fill(static_cast<i8>(kNoNode));
    Blueprint rest;
    Blueprint sub;
    for (u32 i = 0; i < bp.count; ++i) {
        PartNode n = bp.nodes[i];
        if (isInSubtree(bp, static_cast<i32>(i), node)) {
            n.parent = static_cast<i32>(i) == node ? kCoreParent : moved[static_cast<u32>(n.parent)];
            moved[i] = static_cast<i8>(sub.count);
            sub.nodes[sub.count++] = n;
        } else {
            n.parent = n.parent == kCoreParent ? kCoreParent : keep[static_cast<u32>(n.parent)];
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

EditResult graftSubtree(Blueprint& bp, i32 parent, u32 socket, const Blueprint& sub, i32* outIndex) {
    NUTS_BOLTS_ASSERT(sub.count > 0 && sub.nodes[0].parent == kCoreParent, "sub must be rooted at node 0");
    if (parent != kCoreParent && (parent < 0 || parent >= bp.count)) {
        return EditResult::NoSuchSocket;
    }
    if (socket >= getSocketCount(bp, parent)) {
        return EditResult::NoSuchSocket;
    }
    if (findChildAt(bp, parent, socket) != kNoNode) {
        return EditResult::SocketTaken;
    }
    if (bp.count + sub.count > kMaxParts) {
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

void replacePart(Blueprint& bp, i32 node, PartType type, u32* droppedParts, f32* droppedCost,
                 const Tuning* tuning) {
    NUTS_BOLTS_ASSERT(node >= 0 && node < bp.count, "node index out of range");
    const u32 sockets = getPartGeometry(type).socketCount;
    // Remove children on sockets the new type lacks, highest index first so lower indices
    // (including node itself, which precedes its children) stay valid.
    for (i32 i = static_cast<i32>(bp.count) - 1; i > node; --i) {
        if (i < bp.count && bp.nodes[static_cast<u32>(i)].parent == node &&
            bp.nodes[static_cast<u32>(i)].socket >= sockets) {
            Blueprint removed;
            removeSubtree(bp, i, &removed, nullptr);
            if (droppedParts != nullptr) {
                *droppedParts += removed.count;
            }
            if (droppedCost != nullptr && tuning != nullptr) {
                *droppedCost += computeTotalCost(removed, *tuning);
            }
        }
    }
    PartNode& n = bp.nodes[static_cast<u32>(node)];
    n.type = type;
    n.flags = 0;
    const PartGeometry& g = getPartGeometry(type);
    for (i8& b : n.bind) {
        if (g.drive == DriveType::None) {
            b = 0;
        } else if (!g.isPolar && b != 0) {
            b = 1;
        }
    }
}

void cycleBinding(PartNode& node, u32 key) {
    const PartGeometry& g = getPartGeometry(node.type);
    if (g.drive == DriveType::None || key >= kActionButtonCount) {
        return;
    }
    i8& b = node.bind[key];
    if (g.isPolar) {
        b = b == 0 ? i8{1} : (b == 1 ? i8{-1} : i8{0});
    } else {
        b = b == 0 ? i8{1} : i8{0};
    }
}

bool hasBinding(const PartNode& node) {
    for (i8 b : node.bind) {
        if (b != 0) {
            return true;
        }
    }
    return false;
}

u32 findLeastUsedKey(const Blueprint& bp) {
    std::array<u32, kActionButtonCount> uses{};
    for (u32 i = 0; i < bp.count; ++i) {
        for (u32 k = 0; k < kActionButtonCount; ++k) {
            uses[k] += bp.nodes[i].bind[k] != 0 ? 1u : 0u;
        }
    }
    u32 best = 0;
    for (u32 k = 1; k < kActionButtonCount; ++k) {
        if (uses[k] < uses[best]) {
            best = k;
        }
    }
    return best;
}

void markPartsFree(Blueprint& bp) {
    for (u32 i = 0; i < bp.count; ++i) {
        bp.nodes[i].flags |= kNodeFree;
    }
}

f32 computeTotalCost(const Blueprint& bp, const Tuning& t) {
    f32 cost = 0.0f;
    for (u32 i = 0; i < bp.count; ++i) {
        if ((bp.nodes[i].flags & kNodeFree) == 0) {
            cost += getPartStats(t, bp.nodes[i].type).cost;
        }
    }
    return cost;
}

u32 countPaidParts(const Blueprint& bp, PartType type) {
    u32 n = 0;
    for (u32 i = 0; i < bp.count; ++i) {
        n += bp.nodes[i].type == type && (bp.nodes[i].flags & kNodeFree) == 0 ? 1u : 0u;
    }
    return n;
}

f32 computeCouponDiscount(const Blueprint& bp, const Tuning& t, const Coupon& coupon) {
    if (coupon.type >= PartType::Count || countPaidParts(bp, coupon.type) <= coupon.owned) {
        return 0.0f;
    }
    return getPartStats(t, coupon.type).cost * t.market.discount;
}

namespace {

void appendSlots(const Blueprint& bp, i32 parent, u8 depth, SlotList& out) {
    const u32 sockets = getSocketCount(bp, parent);
    for (u32 s = 0; s < sockets; ++s) {
        out.slots[out.count++] = Slot{static_cast<i8>(parent), static_cast<u8>(s), depth};
        const i32 child = findChildAt(bp, parent, s);
        if (child != kNoNode) {
            appendSlots(bp, child, static_cast<u8>(depth + 1), out);
        }
    }
}

} // namespace

SlotList listSlots(const Blueprint& bp) {
    SlotList out;
    appendSlots(bp, kCoreParent, 0, out);
    return out;
}

bool isValidBlueprint(const Blueprint& bp, u32 maxParts) {
    if (bp.count > maxParts || bp.count > kMaxParts) {
        return false;
    }
    for (u32 i = 0; i < bp.count; ++i) {
        const PartNode& n = bp.nodes[i];
        if (n.type >= PartType::Count || n.parent >= static_cast<i32>(i) || n.parent < kCoreParent) {
            return false;
        }
        if (n.socket >= getSocketCount(bp, n.parent) || (n.flags & ~kNodeFlagsKnown) != 0) {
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
