#include <catch2/catch_test_macros.hpp>

#include "blueprint/blueprint.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

TEST_CASE("parts attach to free sockets only", "[blueprint]") {
    Blueprint bp;
    i32 arm = NO_NODE;
    REQUIRE(AddPart(bp, CORE_PARENT, 0, PartType::Arm, &arm) == EditResult::Ok);
    CHECK(AddPart(bp, CORE_PARENT, 0, PartType::Wheel) == EditResult::SocketTaken);
    CHECK(AddPart(bp, CORE_PARENT, 8, PartType::Wheel) == EditResult::NoSuchSocket);
    CHECK(AddPart(bp, arm, 1, PartType::Wheel) == EditResult::NoSuchSocket);
    CHECK(AddPart(bp, arm, 0, PartType::Wheel) == EditResult::Ok);
    CHECK(FindChildAt(bp, arm, 0) == 1);
    CHECK(IsValidBlueprint(bp, MAX_PARTS));
}

TEST_CASE("the part limit is enforced", "[blueprint]") {
    Blueprint bp;
    i32 parent = CORE_PARENT;
    for (u32 i = 0; i < MAX_PARTS; ++i) {
        REQUIRE(AddPart(bp, parent, 0, PartType::Arm, &parent) == EditResult::Ok);
    }
    CHECK(AddPart(bp, parent, 0, PartType::Arm) == EditResult::Full);
    CHECK(bp.count == MAX_PARTS);
}

TEST_CASE("removing a subtree keeps the rest consistent", "[blueprint]") {
    Blueprint bp;
    i32 a = 0, b = 0, c = 0, d = 0;
    AddPart(bp, CORE_PARENT, 0, PartType::Arm, &a);   // 0
    AddPart(bp, a, 0, PartType::Anchor, &b);          // 1
    AddPart(bp, CORE_PARENT, 4, PartType::Wheel, &c); // 2
    AddPart(bp, b, 1, PartType::Claw, &d);            // 3
    AddPart(bp, CORE_PARENT, 2, PartType::Arm);       // 4

    Blueprint cut;
    NodeRemap remap{};
    RemoveSubtree(bp, a, &cut, &remap);
    CHECK(bp.count == 2);
    CHECK(cut.count == 3);
    CHECK(cut.nodes[0].parent == CORE_PARENT);
    CHECK(cut.nodes[2].parent == 1); // claw stays under the anchor
    CHECK(remap[0] == NO_NODE);
    CHECK(remap[2] == 0);
    CHECK(remap[4] == 1);
    CHECK(IsValidBlueprint(bp, MAX_PARTS));
    CHECK(IsValidBlueprint(cut, MAX_PARTS));

    // Grafting the cut piece back restores the same shape.
    i32 root = NO_NODE;
    REQUIRE(GraftSubtree(bp, CORE_PARENT, 0, cut, &root) == EditResult::Ok);
    CHECK(bp.count == 5);
    CHECK(bp.nodes[static_cast<u32>(root)].type == PartType::Arm);
    CHECK(FindChildAt(bp, FindChildAt(bp, root, 0), 1) != NO_NODE);
    CHECK(IsValidBlueprint(bp, MAX_PARTS));
    CHECK(GraftSubtree(bp, CORE_PARENT, 0, cut) == EditResult::SocketTaken);
}

TEST_CASE("replacing a part drops children that no longer fit", "[blueprint]") {
    Tuning t = CreateDefaultTuning();
    Blueprint bp;
    i32 anchor = 0;
    AddPart(bp, CORE_PARENT, 0, PartType::Anchor, &anchor);
    AddPart(bp, anchor, 0, PartType::Wheel);
    AddPart(bp, anchor, 2, PartType::Arm);
    CycleBinding(bp.nodes[1], 0);
    u32 dropped = 0;
    f32 cost = 0.0f;
    ReplacePart(bp, anchor, PartType::Arm, &dropped, &cost, &t);
    CHECK(dropped == 1);
    CHECK(cost == GetPartStats(t, PartType::Arm).cost);
    CHECK(bp.count == 2);
    CHECK(bp.nodes[1].type == PartType::Wheel);
    CHECK(IsValidBlueprint(bp, MAX_PARTS));
}

TEST_CASE("bindings cycle by drive kind", "[blueprint]") {
    PartNode arm{PartType::Arm, CORE_PARENT, 0, 0, {}};
    CycleBinding(arm, 1);
    CHECK(arm.bind[1] == 1);
    CycleBinding(arm, 1);
    CHECK(arm.bind[1] == -1);
    CycleBinding(arm, 1);
    CHECK(arm.bind[1] == 0);
    PartNode jet{PartType::Thruster, CORE_PARENT, 0, 0, {}};
    CycleBinding(jet, 0);
    CycleBinding(jet, 0);
    CHECK(jet.bind[0] == 0);
    PartNode weight{PartType::Anchor, CORE_PARENT, 0, 0, {}};
    CycleBinding(weight, 0);
    CHECK_FALSE(HasBinding(weight));
}

TEST_CASE("slots are listed depth first", "[blueprint]") {
    Blueprint bp;
    i32 arm = 0;
    AddPart(bp, CORE_PARENT, 1, PartType::Arm, &arm);
    const SlotList slots = ListSlots(bp);
    REQUIRE(slots.count == CORE_SOCKETS + 1);
    CHECK(slots.slots[1].socket == 1);
    CHECK(slots.slots[2].parent == arm); // the arm's socket follows the socket it sits in
    CHECK(slots.slots[2].depth == 1);
    CHECK(slots.slots[3].socket == 2);
}

TEST_CASE("costs skip picked-up parts and key use is balanced", "[blueprint]") {
    Tuning t = CreateDefaultTuning();
    Blueprint bp;
    AddPart(bp, CORE_PARENT, 0, PartType::Paddle);
    AddPart(bp, CORE_PARENT, 1, PartType::Wheel);
    CycleBinding(bp.nodes[0], 0);
    CycleBinding(bp.nodes[1], 1);
    CHECK(ComputeTotalCost(bp, t) == 3.0f);
    CHECK(FindLeastUsedKey(bp) == 2);
    MarkPartsFree(bp);
    CHECK(ComputeTotalCost(bp, t) == 0.0f);
}

TEST_CASE("validation rejects unknown flags and out-of-range bindings", "[blueprint]") {
    Blueprint bp;
    REQUIRE(AddPart(bp, CORE_PARENT, 0, PartType::Arm) == EditResult::Ok);
    REQUIRE(IsValidBlueprint(bp, MAX_PARTS));
    Blueprint flagged = bp;
    flagged.nodes[0].flags = 0x80;
    CHECK_FALSE(IsValidBlueprint(flagged, MAX_PARTS));
    flagged.nodes[0].flags = NODE_FREE;
    CHECK(IsValidBlueprint(flagged, MAX_PARTS));
    Blueprint bound = bp;
    bound.nodes[0].bind[2] = 2;
    CHECK_FALSE(IsValidBlueprint(bound, MAX_PARTS));
    bound.nodes[0].bind[2] = -1;
    CHECK(IsValidBlueprint(bound, MAX_PARTS));
}
