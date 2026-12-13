#include <catch2/catch_test_macros.hpp>

#include "blueprint/blueprint.hpp"

using namespace prosthetic;
using namespace prosthetic::game;

TEST_CASE("parts attach to free sockets only", "[blueprint]") {
    Blueprint bp;
    i32 arm = kNoNode;
    REQUIRE(addPart(bp, kCoreParent, 0, PartType::Arm, &arm) == EditResult::Ok);
    CHECK(addPart(bp, kCoreParent, 0, PartType::Wheel) == EditResult::SocketTaken);
    CHECK(addPart(bp, kCoreParent, 8, PartType::Wheel) == EditResult::NoSuchSocket);
    CHECK(addPart(bp, arm, 1, PartType::Wheel) == EditResult::NoSuchSocket);
    CHECK(addPart(bp, arm, 0, PartType::Wheel) == EditResult::Ok);
    CHECK(childAt(bp, arm, 0) == 1);
    CHECK(validate(bp, kMaxParts));
}

TEST_CASE("the part limit is enforced", "[blueprint]") {
    Blueprint bp;
    i32 parent = kCoreParent;
    for (u32 i = 0; i < kMaxParts; ++i) {
        REQUIRE(addPart(bp, parent, 0, PartType::Arm, &parent) == EditResult::Ok);
    }
    CHECK(addPart(bp, parent, 0, PartType::Arm) == EditResult::Full);
    CHECK(bp.count == kMaxParts);
}

TEST_CASE("removing a subtree keeps the rest consistent", "[blueprint]") {
    Blueprint bp;
    i32 a = 0, b = 0, c = 0, d = 0;
    addPart(bp, kCoreParent, 0, PartType::Arm, &a);   // 0
    addPart(bp, a, 0, PartType::Anchor, &b);          // 1
    addPart(bp, kCoreParent, 4, PartType::Wheel, &c); // 2
    addPart(bp, b, 1, PartType::Claw, &d);            // 3
    addPart(bp, kCoreParent, 2, PartType::Arm);       // 4

    Blueprint cut;
    NodeRemap remap{};
    removeSubtree(bp, a, &cut, &remap);
    CHECK(bp.count == 2);
    CHECK(cut.count == 3);
    CHECK(cut.nodes[0].parent == kCoreParent);
    CHECK(cut.nodes[2].parent == 1); // claw stays under the anchor
    CHECK(remap[0] == kNoNode);
    CHECK(remap[2] == 0);
    CHECK(remap[4] == 1);
    CHECK(validate(bp, kMaxParts));
    CHECK(validate(cut, kMaxParts));

    // Grafting the cut piece back restores the same shape.
    i32 root = kNoNode;
    REQUIRE(graft(bp, kCoreParent, 0, cut, &root) == EditResult::Ok);
    CHECK(bp.count == 5);
    CHECK(bp.nodes[static_cast<u32>(root)].type == PartType::Arm);
    CHECK(childAt(bp, childAt(bp, root, 0), 1) != kNoNode);
    CHECK(validate(bp, kMaxParts));
    CHECK(graft(bp, kCoreParent, 0, cut) == EditResult::SocketTaken);
}

TEST_CASE("replacing a part drops children that no longer fit", "[blueprint]") {
    Tuning t = defaultTuning();
    Blueprint bp;
    i32 anchor = 0;
    addPart(bp, kCoreParent, 0, PartType::Anchor, &anchor);
    addPart(bp, anchor, 0, PartType::Wheel);
    addPart(bp, anchor, 2, PartType::Arm);
    cycleBinding(bp.nodes[1], 0);
    u32 dropped = 0;
    f32 cost = 0.0f;
    replacePart(bp, anchor, PartType::Arm, &dropped, &cost, &t);
    CHECK(dropped == 1);
    CHECK(cost == partStats(t, PartType::Arm).cost);
    CHECK(bp.count == 2);
    CHECK(bp.nodes[1].type == PartType::Wheel);
    CHECK(validate(bp, kMaxParts));
}

TEST_CASE("bindings cycle by drive kind", "[blueprint]") {
    PartNode arm{PartType::Arm, kCoreParent, 0, 0, {}};
    cycleBinding(arm, 1);
    CHECK(arm.bind[1] == 1);
    cycleBinding(arm, 1);
    CHECK(arm.bind[1] == -1);
    cycleBinding(arm, 1);
    CHECK(arm.bind[1] == 0);
    PartNode jet{PartType::Thruster, kCoreParent, 0, 0, {}};
    cycleBinding(jet, 0);
    cycleBinding(jet, 0);
    CHECK(jet.bind[0] == 0);
    PartNode weight{PartType::Anchor, kCoreParent, 0, 0, {}};
    cycleBinding(weight, 0);
    CHECK_FALSE(hasBinding(weight));
}

TEST_CASE("slots are listed depth first", "[blueprint]") {
    Blueprint bp;
    i32 arm = 0;
    addPart(bp, kCoreParent, 1, PartType::Arm, &arm);
    const SlotList slots = listSlots(bp);
    REQUIRE(slots.count == kCoreSockets + 1);
    CHECK(slots.slots[1].socket == 1);
    CHECK(slots.slots[2].parent == arm); // the arm's socket follows the socket it sits in
    CHECK(slots.slots[2].depth == 1);
    CHECK(slots.slots[3].socket == 2);
}

TEST_CASE("costs skip picked-up parts and key use is balanced", "[blueprint]") {
    Tuning t = defaultTuning();
    Blueprint bp;
    addPart(bp, kCoreParent, 0, PartType::Paddle);
    addPart(bp, kCoreParent, 1, PartType::Wheel);
    cycleBinding(bp.nodes[0], 0);
    cycleBinding(bp.nodes[1], 1);
    CHECK(totalCost(bp, t) == 3.0f);
    CHECK(leastUsedKey(bp) == 2);
    markFree(bp);
    CHECK(totalCost(bp, t) == 0.0f);
}

TEST_CASE("validation rejects unknown flags and out-of-range bindings", "[blueprint]") {
    Blueprint bp;
    REQUIRE(addPart(bp, kCoreParent, 0, PartType::Arm) == EditResult::Ok);
    REQUIRE(validate(bp, kMaxParts));
    Blueprint flagged = bp;
    flagged.nodes[0].flags = 0x80;
    CHECK_FALSE(validate(flagged, kMaxParts));
    flagged.nodes[0].flags = kNodeFree;
    CHECK(validate(flagged, kMaxParts));
    Blueprint bound = bp;
    bound.nodes[0].bind[2] = 2;
    CHECK_FALSE(validate(bound, kMaxParts));
    bound.nodes[0].bind[2] = -1;
    CHECK(validate(bound, kMaxParts));
}
