#pragma once

#include "core/input_frame.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"

union SDL_Event;

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::platform {

// SDL half of the input World (see input/input_components.hpp): turns SDL events into
// Finger and GamepadDevice entities, and reads keyboard and gamepad state in systems.

inline constexpr u32 KEYBOARD_SCHEME_COUNT = 1;

// Raw state of one gamepad, separated from SDL so the mapping can be unit-tested.
struct GamepadSnapshot {
    f32 leftX = 0.0f;        // [-1, 1], +x right
    f32 leftY = 0.0f;        // [-1, 1], +y DOWN (SDL convention)
    f32 leftTrigger = 0.0f;  // [0, 1]
    f32 rightTrigger = 0.0f; // [0, 1]
    bool isSouthDown = false, isEastDown = false, isWestDown = false, isNorthDown = false;
    bool isLeftShoulderDown = false, isRightShoulderDown = false;
    bool isDpadUpDown = false, isDpadDownDown = false, isDpadLeftDown = false, isDpadRightDown = false;
};

// Keyboard scheme `scheme` read from an SDL keyboard state array (indexed by SDL_Scancode,
// keyCount entries). One player has the whole keyboard:
//   0: A/D or arrows move (W/S or up/down for up and down), Space jump, Shift pick,
//      J K L ; or 1 2 3 4 actions
[[nodiscard]] InputFrame ReadKeyboardFrame(const bool* keys, int keyCount, u32 scheme);

// A/B/X/Y (south/east/west/north) are actions 1-4, a shoulder button or the right trigger
// jumps, the left trigger picks up. The stick has a 0.2 radial dead zone; the d-pad also moves.
[[nodiscard]] InputFrame ReadGamepadFrame(const GamepadSnapshot& pad);

// Applies one SDL event to the input World: gamepad add/remove spawn or destroy
// GamepadDevice entities, finger events drive the Finger entities (finger coordinates must
// already be in render space; Window::PumpEvents converts them), and losing focus or going
// to the background clears all fingers. Call outside iteration.
void HandleInputEvent(ecs::World& w, const SDL_Event& ev);

// Merges keyboard scheme KeyboardBinding::scheme into each bound player's PlayerInputState.
void MergeKeyboardInputSystem(ecs::World& w, const ecs::TickContext& ctx);
// Merges the gamepad in GamepadBinding::slot into each bound player's PlayerInputState.
void MergeGamepadInputSystem(ecs::World& w, const ecs::TickContext& ctx);

// Registers every input system in Phase::Input, in the order they must run: clear, keyboard,
// gamepad, touch stick, touch buttons, touch to players.
void AddInputSystems(ecs::Scheduler& s);

// Closes every gamepad opened by HandleInputEvent. Call before SDL shuts down.
void CloseGamepads(ecs::World& w);

} // namespace nuts_bolts::platform
