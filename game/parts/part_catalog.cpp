#include "parts/part_catalog.hpp"

#include <cmath>

#include "core/assert.hpp"

namespace prosthetic::game {

namespace {

constexpr f32 kPi = 3.14159265358979f;

constexpr PartShape box(f32 hw, f32 hh, f32 cx, f32 cy) {
    return PartShape{false, hw, hh, Vec2{cx, cy}};
}
constexpr PartShape circle(f32 cx, f32 cy, f32 r) {
    return PartShape{true, r, 0.0f, Vec2{cx, cy}};
}
constexpr Socket socket(f32 x, f32 y, f32 angle) {
    return Socket{Vec2{x, y}, angle};
}

// Values match prototype/js/parts.js.
constexpr std::array<PartGeometry, kPartTypeCount> kGeometry{{
    {"Arm",
     'A',
     JointKind::Revolute,
     DriveKind::Servo,
     true,
     0.0f,
     {box(0.5f, 0.11f, 0.5f, 0.0f)},
     1,
     {socket(1.0f, 0.0f, 0.0f)},
     1},
    {"Wheel", 'W', JointKind::Revolute, DriveKind::Spin, true, 0.47f, {circle(0.0f, 0.0f, 0.42f)}, 1, {}, 0},
    {"Piston",
     'P',
     JointKind::Prismatic,
     DriveKind::Piston,
     false,
     0.0f,
     {box(0.3f, 0.09f, 0.35f, 0.0f), box(0.08f, 0.3f, 0.68f, 0.0f)},
     2,
     {socket(0.76f, 0.0f, 0.0f)},
     1},
    {"Jet", 'J', JointKind::Weld, DriveKind::Thrust, false, 0.0f, {box(0.22f, 0.17f, 0.22f, 0.0f)}, 1, {}, 0},
    {"Paddle",
     'D',
     JointKind::Revolute,
     DriveKind::Servo,
     true,
     0.0f,
     {box(0.65f, 0.1f, 0.65f, 0.0f), box(0.28f, 0.34f, 1.5f, 0.0f)},
     2,
     {socket(1.78f, 0.0f, 0.0f)},
     1},
    {"Claw",
     'C',
     JointKind::Weld,
     DriveKind::Grab,
     false,
     0.0f,
     {box(0.12f, 0.3f, 0.12f, 0.0f), box(0.22f, 0.06f, 0.42f, 0.24f), box(0.22f, 0.06f, 0.42f, -0.24f)},
     3,
     {},
     0},
    {"Spinner",
     'S',
     JointKind::Revolute,
     DriveKind::Spin,
     true,
     0.8f,
     {box(0.75f, 0.09f, 0.0f, 0.0f)},
     1,
     {},
     0},
    {"Weight",
     'X',
     JointKind::Weld,
     DriveKind::None,
     false,
     0.0f,
     {box(0.32f, 0.32f, 0.32f, 0.0f)},
     1,
     {socket(0.64f, 0.0f, 0.0f), socket(0.32f, 0.32f, kPi / 2.0f), socket(0.32f, -0.32f, -kPi / 2.0f)},
     3},
    {"Glove",
     'G',
     JointKind::Prismatic,
     DriveKind::Punch,
     false,
     0.0f,
     {box(0.3f, 0.06f, 0.3f, 0.0f), circle(0.78f, 0.0f, 0.27f)},
     2,
     {},
     0},
    {"Balloon",
     'B',
     JointKind::Weld,
     DriveKind::Buoyant,
     false,
     0.0f,
     {box(0.08f, 0.05f, 0.08f, 0.0f), circle(0.58f, 0.0f, 0.42f)},
     2,
     {},
     0},
    {"Horn",
     'H',
     JointKind::Weld,
     DriveKind::Honk,
     false,
     0.0f,
     {box(0.12f, 0.07f, 0.12f, 0.0f), box(0.14f, 0.24f, 0.38f, 0.0f)},
     2,
     {},
     0},
    {"Magnet",
     'M',
     JointKind::Weld,
     DriveKind::Magnet,
     false,
     0.0f,
     {box(0.1f, 0.06f, 0.1f, 0.0f), box(0.14f, 0.28f, 0.34f, 0.0f)},
     2,
     {},
     0},
    {"Suction",
     'U',
     JointKind::Weld,
     DriveKind::Suction,
     false,
     0.0f,
     {box(0.14f, 0.06f, 0.14f, 0.0f), box(0.06f, 0.26f, 0.34f, 0.0f)},
     2,
     {},
     0},
    {"Tape",
     'R',
     JointKind::Weld,
     DriveKind::None,
     false,
     0.0f,
     {box(0.08f, 0.05f, 0.08f, 0.0f), circle(0.36f, 0.0f, 0.22f)},
     2,
     {},
     0},
}};

} // namespace

const PartGeometry& partGeometry(PartType type) {
    PROSTHETIC_ASSERT(type < PartType::Count, "invalid part type");
    return kGeometry[static_cast<u32>(type)];
}

Socket coreSocket(f32 coreRadius, u32 index) {
    PROSTHETIC_ASSERT(index < kCoreSockets, "core socket out of range");
    const f32 a = static_cast<f32>(index) * (kPi / 4.0f);
    return Socket{Vec2{coreRadius * std::cos(a), coreRadius * std::sin(a)}, a};
}

} // namespace prosthetic::game
