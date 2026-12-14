#pragma once

#include <array>

#include "core/math.hpp"
#include "core/types.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

// The fixed shape of every part type (the C++ side of prototype/js/parts.js). Numbers that
// tune how a part plays live in Tuning::parts; this table holds geometry and behaviour kind.
// Local frame of a part: origin = mount point, +x = pointing out of the socket.

enum class PartType : u8 {
    Arm,
    Wheel,
    Piston,
    Thruster,
    Paddle,
    Claw,
    Spinner,
    Anchor,
    Glove,
    Balloon,
    Horn,
    Magnet,
    Suction,
    Tape,
    Count
};
static_assert(static_cast<u32>(PartType::Count) == kPartTypeCount);

enum class JointKind : u8 { Revolute, Prismatic, Weld };

// How the bound action keys drive a part. Dispatched with a switch in partDriveSystem:
// the set of kinds is closed and the hot loop stays predictable (spec 2.6).
// Punch: a press shoots the part out for punchTime, then it comes back; Buoyant: always lifts,
// a held key vents air for a dash; Honk: a press blasts every other rig within honkRadius away;
// Magnet: held, pulls loose parts and other rigs within reach; Suction: held, sticks to the level
// surface it touches. The tape roll is passive (None): debris that touches it sticks.
enum class DriveKind : u8 { None, Servo, Spin, Piston, Thrust, Grab, Punch, Buoyant, Honk, Magnet, Suction };

struct PartShape {
    bool circle;
    f32 halfW; // circle: radius
    f32 halfH; // unused for circles
    Vec2 center;
};

struct Socket {
    Vec2 pos;  // in the part's local frame
    f32 angle; // direction a child points, radians
};

inline constexpr u32 kMaxPartShapes = 3;
inline constexpr u32 kMaxPartSockets = 3;
inline constexpr u32 kCoreSockets = 8;
inline constexpr u32 kMaxSockets = kCoreSockets; // the core has the most sockets

struct PartGeometry {
    const char* name;
    char letter; // one-character label for the build screen
    JointKind joint;
    DriveKind drive;
    bool polar; // bindings can be reversed (+1 / -1); otherwise on/off
    f32 offset; // distance from the socket to the part's origin along the socket direction
    std::array<PartShape, kMaxPartShapes> shapes;
    u8 shapeCount;
    std::array<Socket, kMaxPartSockets> sockets;
    u8 socketCount;
};

const PartGeometry& partGeometry(PartType type);
inline const PartStats& partStats(const Tuning& t, PartType type) {
    return t.parts[static_cast<u32>(type)];
}
inline bool isActuated(PartType type) {
    return partGeometry(type).drive != DriveKind::None;
}

// The core's eight sockets, every 45 degrees on its rim.
Socket coreSocket(f32 coreRadius, u32 index);

} // namespace nuts_bolts::game
