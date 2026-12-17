#pragma once

#include <array>
#include <span>

#include "core/input_frame.hpp"
#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"
#include "input/input_components.hpp"

namespace nuts_bolts::ecs {
class World;
}

namespace nuts_bolts::input {

// Platform-independent half of the input World: setup, finger events and the systems that
// turn touch and per-player state into InputFrames. Nothing here touches SDL, so it is
// tested directly; platform/input_devices.hpp adds keyboard and gamepad systems on top.

inline constexpr u32 TOUCH_BUTTON_COUNT = 6;
inline constexpr u32 MAX_FINGERS = 10;

struct TouchButtonDesc {
    Vec2 center;
    f32 radius;
    u8 mask;
};

// Description of the on-screen controls, in render coordinates (+y down).
struct TouchLayout {
    f32 width = 0.0f;
    f32 height = 0.0f;
    f32 stickZoneRight = 0.0f;
    f32 stickRadius = 0.0f;
    f32 deadZone = 0.0f;
    f32 hitScale = 1.0f;
    std::array<TouchButtonDesc, TOUCH_BUTTON_COUNT> buttons{};

    // Floating stick on the left 45%, jump/pick and the four action buttons on the right.
    // Designed at 1280x720 and scaled with height.
    static TouchLayout Standard(f32 width, f32 height);
};

// ---- Setup (call outside iteration) ----

// Spawns the TouchStick singleton and one TouchButton entity per button.
void SpawnTouchControls(ecs::World& w, const TouchLayout& layout);

// Spawns `count` local players with the default bindings: player i uses keyboard scheme i
// (if it exists) and gamepad slot i; player 0 also gets the touch controls.
void SpawnLocalPlayers(ecs::World& w, u32 count, u32 keyboardSchemes);

// ---- Finger events (call outside iteration, e.g. from the event pump) ----

// Spawns a Finger entity. A down for an id already on screen is treated as a move; beyond
// MAX_FINGERS fingers the event is ignored.
void HandleFingerDown(ecs::World& w, u64 id, Vec2 pos);
void HandleFingerMove(ecs::World& w, u64 id, Vec2 pos);
// Destroys the Finger entity; unknown ids are ignored.
void HandleFingerUp(ecs::World& w, u64 id);
// Destroys every Finger (focus lost or app backgrounded: their finger-ups may never come).
void ClearTouchFingers(ecs::World& w);

// ---- Systems, run in this order in Phase::Input of the input World ----

// Resets every PlayerInputState to a neutral frame.
void ClearPlayerInputSystem(ecs::World& w, const ecs::TickContext& ctx);
// Claims a fresh finger for the stick, releases it when its finger is gone, and computes
// the deflection.
void UpdateTouchStickSystem(ecs::World& w, const ecs::TickContext& ctx);
// Updates TouchButton::held from the fingers.
void UpdateTouchButtonSystem(ecs::World& w, const ecs::TickContext& ctx);
// Merges the stick and held buttons into every player with a TouchBinding.
void MergeTouchInputSystem(ecs::World& w, const ecs::TickContext& ctx);

// ---- Output ----

// out[p] = the frame of LocalPlayer p (players outside out are skipped; slots without a
// player are left untouched).
void CollectInputFrames(ecs::World& w, std::span<InputFrame> out);

// The frame the touch controls alone produce right now (after the systems ran).
[[nodiscard]] InputFrame GetTouchInputFrame(ecs::World& w);

// True once any finger has touched the screen (after the systems ran).
[[nodiscard]] bool HasSeenTouch(ecs::World& w);

} // namespace nuts_bolts::input
