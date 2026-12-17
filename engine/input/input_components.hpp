#pragma once

#include "core/input_frame.hpp"
#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/entity.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::input {

// Components of the client-side input World. Input devices, on-screen controls and local
// players are entities; the systems in touch_systems.hpp and platform/input_devices.hpp
// turn their state into one InputFrame per local player each frame. The simulation World
// never sees any of this: it only receives the resulting InputFrames (spec 2.2).

inline constexpr u32 MAX_LOCAL_PLAYERS = 4;

// ---- Local players and their device bindings (rebinding = changing these components) ----

struct LocalPlayer {
    u8 index; // 0-based player number; its InputFrame goes to inputs[index]
};

// The InputFrame sampled for this player this frame (output of the input systems).
struct PlayerInputState {
    InputFrame frame;
};

struct KeyboardBinding {
    u8 scheme; // keyboard layout, see platform/input_devices.hpp
};

struct GamepadBinding {
    u8 slot; // reads the GamepadDevice entity with the same slot
};

// Tag: this player is driven by the on-screen touch controls.
struct TouchBinding {};

// ---- Devices ----

// One entity per connected gamepad. Holds SDL's joystick id rather than a pointer, so the
// component stays plain data; the platform layer looks the device up by id.
struct GamepadDevice {
    u32 joystickId;
    u8 slot; // lowest free slot when it connected
};

// One entity per finger currently on the screen, spawned on finger-down and destroyed on
// finger-up. position is in render coordinates (+y down).
struct Finger {
    u64 id;             // the platform's finger id
    Vec2 startPosition; // where it landed
    Vec2 position;      // where it is now
    bool isNew;         // landed since the touch systems last ran; cleared by UpdateTouchStickSystem
};

// ---- On-screen controls ----

// Singleton: the floating virtual stick. The first fresh finger that lands left of zoneRightEdge
// while the stick is free becomes the stick finger; its landing point is the base.
struct TouchStick {
    f32 zoneRightEdge;
    f32 radius;        // distance from the base that maps to full deflection
    f32 deadZone;      // fraction of radius that reads as zero
    Vec2 restPosition; // where to draw the idle stick as a hint
    bool hasSeenTouch; // any finger has touched the screen (decides whether to draw the overlay)
    bool isActive;
    ecs::Entity finger; // the stick finger while active
    Vec2 base;
    Vec2 knob; // finger position clamped to radius around base, for drawing
    i8 moveX;  // current deflection as InputFrame axes
    i8 moveY;
};

// One entity per on-screen button. Held while any finger other than the stick finger is
// within radius * hitScale of the center (so sliding between buttons works).
struct TouchButton {
    Vec2 center;
    f32 radius;
    f32 hitScale;
    u8 mask; // InputFrame button bit(s) it sets
    bool isHeld;
};

// Registers every component above, in a fixed order.
void RegisterInputComponents(ecs::World& w);

} // namespace nuts_bolts::input
