#include "parts/part_catalog.hpp"

#include <cmath>

#include "core/assert.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 PI = 3.14159265358979f;

constexpr PartShape MakeBoxShape(f32 hw, f32 hh, f32 cx, f32 cy) {
    return PartShape{false, hw, hh, Vec2{cx, cy}};
}
constexpr PartShape MakeCircleShape(f32 cx, f32 cy, f32 r) {
    return PartShape{true, r, 0.0f, Vec2{cx, cy}};
}
constexpr Socket MakeSocket(f32 x, f32 y, f32 angle) {
    return Socket{Vec2{x, y}, angle};
}

// Values match prototype/js/parts.js.
constexpr std::array<PartGeometry, PART_TYPE_COUNT> GEOMETRY{{
    {"Arm",
     'A',
     JointType::Revolute,
     DriveType::Servo,
     true,
     0.0f,
     {MakeBoxShape(0.5f, 0.11f, 0.5f, 0.0f)},
     1,
     {MakeSocket(1.0f, 0.0f, 0.0f)},
     1},
    {"Wheel",
     'W',
     JointType::Revolute,
     DriveType::Spin,
     true,
     0.47f,
     {MakeCircleShape(0.0f, 0.0f, 0.42f)},
     1,
     {},
     0},
    {"Piston",
     'P',
     JointType::Prismatic,
     DriveType::Piston,
     false,
     0.0f,
     {MakeBoxShape(0.3f, 0.09f, 0.35f, 0.0f), MakeBoxShape(0.08f, 0.3f, 0.68f, 0.0f)},
     2,
     {MakeSocket(0.76f, 0.0f, 0.0f)},
     1},
    {"Jet",
     'J',
     JointType::Weld,
     DriveType::Thrust,
     false,
     0.0f,
     {MakeBoxShape(0.22f, 0.17f, 0.22f, 0.0f)},
     1,
     {},
     0},
    {"Paddle",
     'D',
     JointType::Revolute,
     DriveType::Servo,
     true,
     0.0f,
     {MakeBoxShape(0.65f, 0.1f, 0.65f, 0.0f), MakeBoxShape(0.28f, 0.34f, 1.5f, 0.0f)},
     2,
     {MakeSocket(1.78f, 0.0f, 0.0f)},
     1},
    {"Claw",
     'C',
     JointType::Weld,
     DriveType::Grab,
     false,
     0.0f,
     {MakeBoxShape(0.12f, 0.3f, 0.12f, 0.0f), MakeBoxShape(0.22f, 0.06f, 0.42f, 0.24f),
      MakeBoxShape(0.22f, 0.06f, 0.42f, -0.24f)},
     3,
     {},
     0},
    {"Spinner",
     'S',
     JointType::Revolute,
     DriveType::Spin,
     true,
     0.8f,
     {MakeBoxShape(0.75f, 0.09f, 0.0f, 0.0f)},
     1,
     {},
     0},
    {"Weight",
     'X',
     JointType::Weld,
     DriveType::None,
     false,
     0.0f,
     {MakeBoxShape(0.32f, 0.32f, 0.32f, 0.0f)},
     1,
     {MakeSocket(0.64f, 0.0f, 0.0f), MakeSocket(0.32f, 0.32f, PI / 2.0f),
      MakeSocket(0.32f, -0.32f, -PI / 2.0f)},
     3},
    {"Glove",
     'G',
     JointType::Prismatic,
     DriveType::Punch,
     false,
     0.0f,
     {MakeBoxShape(0.3f, 0.06f, 0.3f, 0.0f), MakeCircleShape(0.78f, 0.0f, 0.27f)},
     2,
     {},
     0},
    {"Balloon",
     'B',
     JointType::Weld,
     DriveType::Buoyant,
     false,
     0.0f,
     {MakeBoxShape(0.08f, 0.05f, 0.08f, 0.0f), MakeCircleShape(0.58f, 0.0f, 0.42f)},
     2,
     {},
     0},
    {"Horn",
     'H',
     JointType::Weld,
     DriveType::Honk,
     false,
     0.0f,
     {MakeBoxShape(0.12f, 0.07f, 0.12f, 0.0f), MakeBoxShape(0.14f, 0.24f, 0.38f, 0.0f)},
     2,
     {},
     0},
    {"Magnet",
     'M',
     JointType::Weld,
     DriveType::Magnet,
     false,
     0.0f,
     {MakeBoxShape(0.1f, 0.06f, 0.1f, 0.0f), MakeBoxShape(0.14f, 0.28f, 0.34f, 0.0f)},
     2,
     {},
     0},
    {"Suction",
     'U',
     JointType::Weld,
     DriveType::Suction,
     false,
     0.0f,
     {MakeBoxShape(0.14f, 0.06f, 0.14f, 0.0f), MakeBoxShape(0.06f, 0.26f, 0.34f, 0.0f)},
     2,
     {},
     0},
    {"Tape",
     'R',
     JointType::Weld,
     DriveType::None,
     false,
     0.0f,
     {MakeBoxShape(0.08f, 0.05f, 0.08f, 0.0f), MakeCircleShape(0.36f, 0.0f, 0.22f)},
     2,
     {},
     0},
}};

} // namespace

const PartGeometry& GetPartGeometry(PartType type) {
    NUTS_BOLTS_ASSERT(type < PartType::Count, "invalid part type");
    return GEOMETRY[static_cast<u32>(type)];
}

Socket GetCoreSocket(f32 coreRadius, u32 index) {
    NUTS_BOLTS_ASSERT(index < CORE_SOCKETS, "core socket out of range");
    const f32 a = static_cast<f32>(index) * (PI / 4.0f);
    return Socket{Vec2{coreRadius * std::cos(a), coreRadius * std::sin(a)}, a};
}

} // namespace nuts_bolts::game
