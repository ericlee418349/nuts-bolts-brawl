#include "blueprint/starter_blueprint.hpp"

#include "parts/part_catalog.hpp"

namespace nuts_bolts::game {

namespace {

void SetBinding(Blueprint& bp, i32 node, u32 key, i8 value) {
    bp.nodes[static_cast<u32>(node)].bind[key] = value;
}

} // namespace

Blueprint CreateStarterBlueprint(u32 variant) {
    Blueprint bp;
    i32 n = 0;
    // Every design rolls on two wheels under the core, both on action 1.
    AddPart(bp, CORE_PARENT, 5, PartType::Wheel, &n);
    SetBinding(bp, n, 0, 1);
    AddPart(bp, CORE_PARENT, 7, PartType::Wheel, &n);
    SetBinding(bp, n, 0, 1);
    switch (variant % 4) {
    case 0:
        AddPart(bp, CORE_PARENT, 1, PartType::Arm, &n);
        SetBinding(bp, n, 1, 1);
        SetBinding(bp, n, 2, -1);
        AddPart(bp, n, 0, PartType::Paddle, &n);
        break;
    case 1:
        AddPart(bp, CORE_PARENT, 0, PartType::Spinner, &n);
        SetBinding(bp, n, 1, 1);
        AddPart(bp, CORE_PARENT, 3, PartType::Thruster, &n);
        SetBinding(bp, n, 2, 1);
        break;
    case 2:
        AddPart(bp, CORE_PARENT, 0, PartType::Piston, &n);
        SetBinding(bp, n, 1, 1);
        AddPart(bp, n, 0, PartType::Claw, &n);
        SetBinding(bp, n, 2, 1);
        break;
    default:
        AddPart(bp, CORE_PARENT, 2, PartType::Arm, &n);
        SetBinding(bp, n, 1, 1);
        AddPart(bp, n, 0, PartType::Anchor, &n);
        AddPart(bp, CORE_PARENT, 4, PartType::Paddle, &n);
        SetBinding(bp, n, 2, 1);
        break;
    }
    return bp;
}

} // namespace nuts_bolts::game
