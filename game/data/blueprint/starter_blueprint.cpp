#include "blueprint/starter_blueprint.hpp"

#include "parts/part_catalog.hpp"

namespace nuts_bolts::game {

namespace {

void bind(Blueprint& bp, i32 node, u32 key, i8 value) {
    bp.nodes[static_cast<u32>(node)].bind[key] = value;
}

} // namespace

Blueprint starterBlueprint(u32 variant) {
    Blueprint bp;
    i32 n = 0;
    // Every design rolls on two wheels under the core, both on action 1.
    addPart(bp, kCoreParent, 5, PartType::Wheel, &n);
    bind(bp, n, 0, 1);
    addPart(bp, kCoreParent, 7, PartType::Wheel, &n);
    bind(bp, n, 0, 1);
    switch (variant % 4) {
    case 0:
        addPart(bp, kCoreParent, 1, PartType::Arm, &n);
        bind(bp, n, 1, 1);
        bind(bp, n, 2, -1);
        addPart(bp, n, 0, PartType::Paddle, &n);
        break;
    case 1:
        addPart(bp, kCoreParent, 0, PartType::Spinner, &n);
        bind(bp, n, 1, 1);
        addPart(bp, kCoreParent, 3, PartType::Thruster, &n);
        bind(bp, n, 2, 1);
        break;
    case 2:
        addPart(bp, kCoreParent, 0, PartType::Piston, &n);
        bind(bp, n, 1, 1);
        addPart(bp, n, 0, PartType::Claw, &n);
        bind(bp, n, 2, 1);
        break;
    default:
        addPart(bp, kCoreParent, 2, PartType::Arm, &n);
        bind(bp, n, 1, 1);
        addPart(bp, n, 0, PartType::Anchor, &n);
        addPart(bp, kCoreParent, 4, PartType::Paddle, &n);
        bind(bp, n, 2, 1);
        break;
    }
    return bp;
}

} // namespace nuts_bolts::game
