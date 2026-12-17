#include "platform/input_devices.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

#include "core/fixed_vector.hpp"
#include "ecs/world.hpp"
#include "input/input_components.hpp"
#include "input/touch_systems.hpp"

namespace nuts_bolts::platform {

using ecs::Entity;
using ecs::TickContext;
using ecs::World;
using input::GamepadBinding;
using input::GamepadDevice;
using input::KeyboardBinding;
using input::PlayerInputState;

namespace {

// Every control has up to two keys (SDL_SCANCODE_UNKNOWN: none).
using Keys = std::array<SDL_Scancode, 2>;

struct KeyScheme {
    Keys left, right, up, down;
    Keys jump, pick;
    std::array<Keys, ACTION_BUTTON_COUNT> actions;
};

constexpr std::array<KeyScheme, KEYBOARD_SCHEME_COUNT> SCHEMES{{
    {{SDL_SCANCODE_A, SDL_SCANCODE_LEFT},
     {SDL_SCANCODE_D, SDL_SCANCODE_RIGHT},
     {SDL_SCANCODE_W, SDL_SCANCODE_UP},
     {SDL_SCANCODE_S, SDL_SCANCODE_DOWN},
     {SDL_SCANCODE_SPACE, SDL_SCANCODE_UNKNOWN},
     {SDL_SCANCODE_LSHIFT, SDL_SCANCODE_RSHIFT},
     {{{SDL_SCANCODE_J, SDL_SCANCODE_1},
       {SDL_SCANCODE_K, SDL_SCANCODE_2},
       {SDL_SCANCODE_L, SDL_SCANCODE_3},
       {SDL_SCANCODE_SEMICOLON, SDL_SCANCODE_4}}}},
}};

constexpr f32 STICK_DEAD_ZONE = 0.2f;
constexpr f32 TRIGGER_THRESHOLD = 0.5f;
constexpr u32 MAX_GAMEPADS = input::MAX_LOCAL_PLAYERS;

bool IsKeyDown(const bool* keys, int keyCount, const Keys& any) {
    return std::any_of(any.begin(), any.end(), [&](SDL_Scancode sc) {
        const int i = static_cast<int>(sc);
        return sc != SDL_SCANCODE_UNKNOWN && i < keyCount && keys[i];
    });
}

void SetButtonBits(u8& bits, bool isOn, u8 mask) {
    if (isOn) bits = static_cast<u8>(bits | mask);
}

i8 ToDigitalAxis(bool isNegative, bool isPositive) {
    return static_cast<i8>((isPositive ? AXIS_MAX : 0) - (isNegative ? AXIS_MAX : 0));
}

GamepadSnapshot ReadGamepadSnapshot(SDL_Gamepad* pad) {
    constexpr f32 AXIS_SCALE = 1.0f / 32767.0f;
    GamepadSnapshot s;
    s.leftX = static_cast<f32>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX)) * AXIS_SCALE;
    s.leftY = static_cast<f32>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY)) * AXIS_SCALE;
    s.leftTrigger = static_cast<f32>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) * AXIS_SCALE;
    s.rightTrigger = static_cast<f32>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) * AXIS_SCALE;
    s.isSouthDown = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH);
    s.isEastDown = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST);
    s.isWestDown = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_WEST);
    s.isNorthDown = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_NORTH);
    s.isLeftShoulderDown = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
    s.isRightShoulderDown = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
    s.isDpadUpDown = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP);
    s.isDpadDownDown = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
    s.isDpadLeftDown = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
    s.isDpadRightDown = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
    return s;
}

void HandleGamepadAdded(World& w, SDL_JoystickID id) {
    std::array<bool, MAX_GAMEPADS> used{};
    w.Query<GamepadDevice>().Each([&](Entity, GamepadDevice& d) {
        if (d.slot < MAX_GAMEPADS) used[d.slot] = true;
    });
    const auto freeSlot = std::find(used.begin(), used.end(), false);
    if (freeSlot == used.end()) {
        return; // every player already has a gamepad; ignore extras
    }
    if (SDL_OpenGamepad(id) == nullptr) {
        SDL_Log("SDL_OpenGamepad failed: %s", SDL_GetError());
        return;
    }
    w.SpawnWith(GamepadDevice{static_cast<u32>(id), static_cast<u8>(freeSlot - used.begin())});
}

void HandleGamepadRemoved(World& w, SDL_JoystickID id) {
    Entity found{};
    w.Query<GamepadDevice>().Each([&](Entity e, GamepadDevice& d) {
        if (d.joystickId == static_cast<u32>(id)) found = e;
    });
    if (!found.IsNull()) {
        SDL_CloseGamepad(SDL_GetGamepadFromID(id));
        w.Destroy(found);
    }
}

} // namespace

InputFrame ReadKeyboardFrame(const bool* keys, int keyCount, u32 scheme) {
    if (keys == nullptr || scheme >= KEYBOARD_SCHEME_COUNT) {
        return {};
    }
    const KeyScheme& s = SCHEMES[scheme];
    InputFrame f;
    f.moveX = ToDigitalAxis(IsKeyDown(keys, keyCount, s.left), IsKeyDown(keys, keyCount, s.right));
    f.moveY = ToDigitalAxis(IsKeyDown(keys, keyCount, s.down), IsKeyDown(keys, keyCount, s.up));
    u8 b = 0;
    SetButtonBits(b, IsKeyDown(keys, keyCount, s.jump), ButtonJump);
    SetButtonBits(b, IsKeyDown(keys, keyCount, s.pick), ButtonPick);
    for (int i = 0; i < ACTION_BUTTON_COUNT; ++i) {
        SetButtonBits(b, IsKeyDown(keys, keyCount, s.actions[static_cast<std::size_t>(i)]),
                      GetActionButton(i));
    }
    f.buttons = b;
    return f;
}

InputFrame ReadGamepadFrame(const GamepadSnapshot& pad) {
    InputFrame f;
    // Radial dead zone, rescaled so movement starts at 0 just outside it.
    const f32 len = std::sqrt(pad.leftX * pad.leftX + pad.leftY * pad.leftY);
    if (len > STICK_DEAD_ZONE) {
        const f32 scale = std::min(1.0f, (len - STICK_DEAD_ZONE) / (1.0f - STICK_DEAD_ZONE)) / len;
        f.moveX = AxisFromFloat(pad.leftX * scale);
        f.moveY = AxisFromFloat(-pad.leftY * scale); // SDL +y is down
    }
    f = MergeInputFrames(f, InputFrame{ToDigitalAxis(pad.isDpadLeftDown, pad.isDpadRightDown),
                                       ToDigitalAxis(pad.isDpadDownDown, pad.isDpadUpDown), 0, 0});

    u8 b = 0;
    SetButtonBits(b,
                  pad.isLeftShoulderDown || pad.isRightShoulderDown || pad.rightTrigger > TRIGGER_THRESHOLD,
                  ButtonJump);
    SetButtonBits(b, pad.leftTrigger > TRIGGER_THRESHOLD, ButtonPick);
    SetButtonBits(b, pad.isSouthDown, ButtonAction1);
    SetButtonBits(b, pad.isEastDown, ButtonAction2);
    SetButtonBits(b, pad.isWestDown, ButtonAction3);
    SetButtonBits(b, pad.isNorthDown, ButtonAction4);
    f.buttons = b;
    return f;
}

void HandleInputEvent(World& w, const SDL_Event& ev) {
    switch (ev.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        HandleGamepadAdded(w, ev.gdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        HandleGamepadRemoved(w, ev.gdevice.which);
        break;
    case SDL_EVENT_FINGER_DOWN:
        input::HandleFingerDown(w, ev.tfinger.fingerID, Vec2{ev.tfinger.x, ev.tfinger.y});
        break;
    case SDL_EVENT_FINGER_MOTION:
        input::HandleFingerMove(w, ev.tfinger.fingerID, Vec2{ev.tfinger.x, ev.tfinger.y});
        break;
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        input::HandleFingerUp(w, ev.tfinger.fingerID);
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        // Finger-up events for touches in progress may never arrive.
        input::ClearTouchFingers(w);
        break;
    default:
        break;
    }
}

void MergeKeyboardInputSystem(World& w, const TickContext&) {
    int keyCount = 0;
    const bool* keys = SDL_GetKeyboardState(&keyCount);
    w.Query<PlayerInputState, KeyboardBinding>().Each([&](Entity, PlayerInputState& s, KeyboardBinding& k) {
        s.frame = MergeInputFrames(s.frame, ReadKeyboardFrame(keys, keyCount, k.scheme));
    });
}

void MergeGamepadInputSystem(World& w, const TickContext&) {
    // Read each connected pad once, then hand the frames to the bound players.
    std::array<InputFrame, MAX_GAMEPADS> frames{};
    std::array<bool, MAX_GAMEPADS> connected{};
    w.Query<GamepadDevice>().Each([&](Entity, GamepadDevice& d) {
        SDL_Gamepad* pad = SDL_GetGamepadFromID(static_cast<SDL_JoystickID>(d.joystickId));
        if (pad != nullptr && d.slot < MAX_GAMEPADS) {
            frames[d.slot] = ReadGamepadFrame(ReadGamepadSnapshot(pad));
            connected[d.slot] = true;
        }
    });
    w.Query<PlayerInputState, GamepadBinding>().Each([&](Entity, PlayerInputState& s, GamepadBinding& g) {
        if (g.slot < MAX_GAMEPADS && connected[g.slot]) {
            s.frame = MergeInputFrames(s.frame, frames[g.slot]);
        }
    });
}

void AddInputSystems(ecs::Scheduler& s) {
    using ecs::Phase;
    s.Add(Phase::Input, "ClearPlayerInput", &input::ClearPlayerInputSystem);
    s.Add(Phase::Input, "MergeKeyboardInput", &MergeKeyboardInputSystem);
    s.Add(Phase::Input, "MergeGamepadInput", &MergeGamepadInputSystem);
    s.Add(Phase::Input, "UpdateTouchStick", &input::UpdateTouchStickSystem);
    s.Add(Phase::Input, "UpdateTouchButton", &input::UpdateTouchButtonSystem);
    s.Add(Phase::Input, "MergeTouchInput", &input::MergeTouchInputSystem);
}

void CloseGamepads(World& w) {
    FixedVector<Entity, MAX_GAMEPADS> doomed;
    w.Query<GamepadDevice>().Each([&](Entity e, GamepadDevice& d) {
        SDL_CloseGamepad(SDL_GetGamepadFromID(static_cast<SDL_JoystickID>(d.joystickId)));
        if (!doomed.IsFull()) doomed.push_back(e);
    });
    for (const Entity e : doomed) {
        w.Destroy(e);
    }
}

} // namespace nuts_bolts::platform
