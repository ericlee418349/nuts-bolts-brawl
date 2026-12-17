#pragma once

#include <array>
#include <type_traits>

#include "core/input_frame.hpp"
#include "core/types.hpp"
#include "parts/part_catalog.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

// A rig design: a tree of parts rooted at the core, stored as a flat array (spec 2.6).
// Invariant: a node's parent index is smaller than its own, so building a rig is one
// forward pass and the whole thing is trivially copyable (memcpy into replays).

inline constexpr u32 MAX_PARTS = 16;
inline constexpr i8 CORE_PARENT = -1;
inline constexpr i32 NO_NODE = -1;
inline constexpr u8 NODE_FREE = 1u << 0;          // picked up from someone else: removing it refunds nothing
inline constexpr u8 NODE_FLAGS_KNOWN = NODE_FREE; // every defined flag bit

struct PartNode {
    PartType type;
    i8 parent; // parent node index, or CORE_PARENT
    u8 socket; // socket on the parent
    u8 flags;
    std::array<i8, ACTION_BUTTON_COUNT> bind; // per action key: 0 off, +1 on, -1 reversed
};
static_assert(sizeof(PartNode) == 8);

struct Blueprint {
    std::array<PartNode, MAX_PARTS> nodes{};
    u8 count = 0;
};
static_assert(std::is_trivially_copyable_v<Blueprint>);

// Old index -> new index after a removal (NO_NODE for removed nodes).
using NodeRemap = std::array<i8, MAX_PARTS>;

enum class EditResult : u8 { Ok, SocketTaken, NoSuchSocket, Full };

u32 GetSocketCount(const Blueprint& bp, i32 parent); // parent may be CORE_PARENT
i32 FindChildAt(const Blueprint& bp, i32 parent, u32 socket);
bool IsInSubtree(const Blueprint& bp, i32 node, i32 root);

// Appends a part at a free socket. outIndex receives the new node's index.
EditResult AddPart(Blueprint& bp, i32 parent, u32 socket, PartType type, i32* outIndex = nullptr);

// Removes node and its whole subtree, keeping the order of the rest. If extracted is not
// null it receives the subtree with its root's parent set to CORE_PARENT; if remap is not
// null it receives where every old index went.
void RemoveSubtree(Blueprint& bp, i32 node, Blueprint* extracted, NodeRemap* remap);

// Appends a copy of sub (rooted at its node 0) under parent at socket. Fails without change
// if the socket is taken or the parts would not fit. outIndex receives the root's new index.
EditResult GraftSubtree(Blueprint& bp, i32 parent, u32 socket, const Blueprint& sub, i32* outIndex = nullptr);

// Changes a node's type. Children on sockets the new type lacks are removed and returned in
// dropped (summed into one count for refunds); bindings are cleaned for the new drive.
void ReplacePart(Blueprint& bp, i32 node, PartType type, u32* droppedParts = nullptr,
                 f32* droppedCost = nullptr, const Tuning* tuning = nullptr);

// Off -> on -> reversed -> off for polar parts, off <-> on otherwise; nothing for parts
// without a drive.
void CycleBinding(PartNode& node, u32 key);
bool HasBinding(const PartNode& node);
// The action key bound to the fewest parts (lowest index on ties).
u32 FindLeastUsedKey(const Blueprint& bp);
// Marks every node as picked up.
void MarkPartsFree(Blueprint& bp);

f32 ComputeTotalCost(const Blueprint& bp, const Tuning& t); // free nodes cost nothing
// Market coupon (spec 1.6): the first part of its type bought with it costs market.discount
// less. Parts of that type the design already held do not count: owned is how many paid ones
// there were when the build started. type == PartType::Count: no coupon.
struct Coupon {
    PartType type = PartType::Count;
    u8 owned = 0;
};
u32 CountPaidParts(const Blueprint& bp, PartType type); // nodes of type that are not free
f32 ComputeCouponDiscount(const Blueprint& bp, const Tuning& t, const Coupon& coupon);

// Sockets in depth-first order (core sockets first, each followed by its child's subtree),
// so a cursor moving through the list follows the tree.
struct Slot {
    i8 parent;
    u8 socket;
    u8 depth;
};
inline constexpr u32 MAX_SLOTS = CORE_SOCKETS + MAX_PARTS * MAX_PART_SOCKETS;
struct SlotList {
    std::array<Slot, MAX_SLOTS> slots{};
    u32 count = 0;
};
SlotList ListSlots(const Blueprint& bp);

// Checks the invariants: parent order, sockets in range and unique, part limit.
bool IsValidBlueprint(const Blueprint& bp, u32 maxParts);

} // namespace nuts_bolts::game
