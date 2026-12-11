#pragma once

#include <array>

#include "core/input_frame.hpp"
#include "core/types.hpp"
#include "input/touch_controls.hpp"

union SDL_Event;
struct SDL_Gamepad;

namespace po {

inline constexpr u32 kMaxLocalPlayers = 4;
inline constexpr u32 kKeyboardSchemeCount = 3;

// Raw state of one gamepad, separated from SDL so the mapping can be unit-tested.
struct GamepadSnapshot {
    f32 leftX = 0.0f;        // [-1, 1], +x right
    f32 leftY = 0.0f;        // [-1, 1], +y DOWN (SDL convention)
    f32 leftTrigger = 0.0f;  // [0, 1]
    f32 rightTrigger = 0.0f; // [0, 1]
    bool south = false, east = false, west = false, north = false;
    bool leftShoulder = false, rightShoulder = false;
    bool dpadUp = false, dpadDown = false, dpadLeft = false, dpadRight = false;
};

// Keyboard scheme `scheme` (0..kKeyboardSchemeCount-1) read from an SDL keyboard state array
// (indexed by SDL_Scancode, keyCount entries). Schemes follow the prototype:
//   0: A/D move, W jump (also up), S pick (also down), Q E R F actions
//   1: J/L move, I jump, K pick, U O P ; actions
//   2: arrows move, Up jump, Down pick, keypad 1 2 3 0 actions
[[nodiscard]] InputFrame keyboardFrame(const bool* keys, int keyCount, u32 scheme);

// A/B/X/Y (south/east/west/north) are actions 1-4, a shoulder button or the right trigger
// jumps, the left trigger picks up. The stick has a 0.2 radial dead zone; the d-pad also moves.
[[nodiscard]] InputFrame gamepadFrame(const GamepadSnapshot& pad);

// Collects SDL input into per-player InputFrames: keyboard scheme i, gamepad i and (for
// player 0 only) the touch controls all drive player i. Gamepads are assigned to players in
// connection order. Feed it every event through handleEvent; finger events must already be
// in render coordinates (Window::pumpEvents converts them).
class InputSampler {
public:
    explicit InputSampler(const input::TouchLayout& touchLayout);
    ~InputSampler();
    InputSampler(const InputSampler&) = delete;
    InputSampler& operator=(const InputSampler&) = delete;

    void handleEvent(const SDL_Event& ev);

    [[nodiscard]] InputFrame sample(u32 player) const;

    [[nodiscard]] const input::TouchControls& touch() const { return touch_; }
    // True once any finger event arrived; used to decide whether to draw the touch overlay.
    [[nodiscard]] bool touchSeen() const { return touchSeen_; }

private:
    input::TouchControls touch_;
    std::array<SDL_Gamepad*, kMaxLocalPlayers> pads_{};
    bool touchSeen_ = false;
};

} // namespace po
