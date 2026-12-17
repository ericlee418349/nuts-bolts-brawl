#pragma once

#include <algorithm>

#include "core/types.hpp"

namespace nuts_bolts {

// Button bits of InputFrame::buttons.
enum Button : u8 {
    kButtonJump = 1u << 0,
    kButtonPick = 1u << 1,
    kButtonAction1 = 1u << 2,
    kButtonAction2 = 1u << 3,
    kButtonAction3 = 1u << 4,
    kButtonAction4 = 1u << 5,
};

inline constexpr int kActionButtonCount = 4;
inline constexpr i8 kAxisMax = 127;

// One player's input for one simulation tick (spec 2.2). The simulation reads only this,
// never a device, so a recorded sequence of frames replays a match exactly. Kept at 4 bytes
// so a match's input recording stays small (4 players x 60 Hz).
// Axes use +x = right and +y = up, in [-127, 127].
struct InputFrame {
    i8 moveX = 0;
    i8 moveY = 0;
    u8 buttons = 0;
    u8 reserved = 0;

    friend constexpr bool operator==(InputFrame, InputFrame) = default;
};
static_assert(sizeof(InputFrame) == 4, "InputFrame must stay 4 bytes for input recordings");

constexpr bool isHeld(InputFrame f, u8 buttonMask) {
    return (f.buttons & buttonMask) != 0;
}

// Pressed this tick but not the previous one.
constexpr bool isJustPressed(InputFrame now, InputFrame prev, u8 buttonMask) {
    return isHeld(now, buttonMask) && !isHeld(prev, buttonMask);
}

constexpr u8 getActionButton(int index) {
    return static_cast<u8>(kButtonAction1 << index);
}

// Converts a float axis in [-1, 1] (clamped) to the i8 range, rounding to nearest.
constexpr i8 axisFromFloat(f32 v) {
    const f32 clamped = std::clamp(v, -1.0f, 1.0f) * static_cast<f32>(kAxisMax);
    return static_cast<i8>(clamped >= 0.0f ? clamped + 0.5f : clamped - 0.5f);
}

constexpr f32 axisToFloat(i8 v) {
    return static_cast<f32>(v) / static_cast<f32>(kAxisMax);
}

// Combines two devices driving the same player: buttons are OR-ed, and on each axis the
// input with the larger magnitude wins (so an idle device never cancels an active one).
constexpr InputFrame mergeInputFrames(InputFrame a, InputFrame b) {
    auto pick = [](i8 x, i8 y) { return (x < 0 ? -x : x) >= (y < 0 ? -y : y) ? x : y; };
    return InputFrame{pick(a.moveX, b.moveX), pick(a.moveY, b.moveY), static_cast<u8>(a.buttons | b.buttons),
                      0};
}

} // namespace nuts_bolts
