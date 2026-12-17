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
    std::array<Keys, kActionButtonCount> actions;
};

constexpr std::array<KeyScheme, kKeyboardSchemeCount> kSchemes{{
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

constexpr f32 kStickDeadZone = 0.2f;
constexpr f32 kTriggerThreshold = 0.5f;
constexpr u32 kMaxGamepads = input::kMaxLocalPlayers;

bool isKeyDown(const bool* keys, int keyCount, const Keys& any) {
    return std::any_of(any.begin(), any.end(), [&](SDL_Scancode sc) {
        const int i = static_cast<int>(sc);
        return sc != SDL_SCANCODE_UNKNOWN && i < keyCount && keys[i];
    });
}

void setButtonBits(u8& bits, bool isOn, u8 mask) {
    if (isOn) bits = static_cast<u8>(bits | mask);
}

i8 toDigitalAxis(bool isNegative, bool isPositive) {
    return static_cast<i8>((isPositive ? kAxisMax : 0) - (isNegative ? kAxisMax : 0));
}

GamepadSnapshot readGamepadSnapshot(SDL_Gamepad* pad) {
    constexpr f32 kAxisScale = 1.0f / 32767.0f;
    GamepadSnapshot s;
    s.leftX = static_cast<f32>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX)) * kAxisScale;
    s.leftY = static_cast<f32>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY)) * kAxisScale;
    s.leftTrigger = static_cast<f32>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) * kAxisScale;
    s.rightTrigger = static_cast<f32>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) * kAxisScale;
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

void handleGamepadAdded(World& w, SDL_JoystickID id) {
    std::array<bool, kMaxGamepads> used{};
    w.query<GamepadDevice>().each([&](Entity, GamepadDevice& d) {
        if (d.slot < kMaxGamepads) used[d.slot] = true;
    });
    const auto freeSlot = std::find(used.begin(), used.end(), false);
    if (freeSlot == used.end()) {
        return; // every player already has a gamepad; ignore extras
    }
    if (SDL_OpenGamepad(id) == nullptr) {
        SDL_Log("SDL_OpenGamepad failed: %s", SDL_GetError());
        return;
    }
    w.spawnWith(GamepadDevice{static_cast<u32>(id), static_cast<u8>(freeSlot - used.begin())});
}

void handleGamepadRemoved(World& w, SDL_JoystickID id) {
    Entity found{};
    w.query<GamepadDevice>().each([&](Entity e, GamepadDevice& d) {
        if (d.joystickId == static_cast<u32>(id)) found = e;
    });
    if (!found.isNull()) {
        SDL_CloseGamepad(SDL_GetGamepadFromID(id));
        w.destroy(found);
    }
}

} // namespace

InputFrame readKeyboardFrame(const bool* keys, int keyCount, u32 scheme) {
    if (keys == nullptr || scheme >= kKeyboardSchemeCount) {
        return {};
    }
    const KeyScheme& s = kSchemes[scheme];
    InputFrame f;
    f.moveX = toDigitalAxis(isKeyDown(keys, keyCount, s.left), isKeyDown(keys, keyCount, s.right));
    f.moveY = toDigitalAxis(isKeyDown(keys, keyCount, s.down), isKeyDown(keys, keyCount, s.up));
    u8 b = 0;
    setButtonBits(b, isKeyDown(keys, keyCount, s.jump), kButtonJump);
    setButtonBits(b, isKeyDown(keys, keyCount, s.pick), kButtonPick);
    for (int i = 0; i < kActionButtonCount; ++i) {
        setButtonBits(b, isKeyDown(keys, keyCount, s.actions[static_cast<std::size_t>(i)]),
                      getActionButton(i));
    }
    f.buttons = b;
    return f;
}

InputFrame readGamepadFrame(const GamepadSnapshot& pad) {
    InputFrame f;
    // Radial dead zone, rescaled so movement starts at 0 just outside it.
    const f32 len = std::sqrt(pad.leftX * pad.leftX + pad.leftY * pad.leftY);
    if (len > kStickDeadZone) {
        const f32 scale = std::min(1.0f, (len - kStickDeadZone) / (1.0f - kStickDeadZone)) / len;
        f.moveX = axisFromFloat(pad.leftX * scale);
        f.moveY = axisFromFloat(-pad.leftY * scale); // SDL +y is down
    }
    f = mergeInputFrames(f, InputFrame{toDigitalAxis(pad.isDpadLeftDown, pad.isDpadRightDown),
                                       toDigitalAxis(pad.isDpadDownDown, pad.isDpadUpDown), 0, 0});

    u8 b = 0;
    setButtonBits(b,
                  pad.isLeftShoulderDown || pad.isRightShoulderDown || pad.rightTrigger > kTriggerThreshold,
                  kButtonJump);
    setButtonBits(b, pad.leftTrigger > kTriggerThreshold, kButtonPick);
    setButtonBits(b, pad.isSouthDown, kButtonAction1);
    setButtonBits(b, pad.isEastDown, kButtonAction2);
    setButtonBits(b, pad.isWestDown, kButtonAction3);
    setButtonBits(b, pad.isNorthDown, kButtonAction4);
    f.buttons = b;
    return f;
}

void handleInputEvent(World& w, const SDL_Event& ev) {
    switch (ev.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        handleGamepadAdded(w, ev.gdevice.which);
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        handleGamepadRemoved(w, ev.gdevice.which);
        break;
    case SDL_EVENT_FINGER_DOWN:
        input::handleFingerDown(w, ev.tfinger.fingerID, Vec2{ev.tfinger.x, ev.tfinger.y});
        break;
    case SDL_EVENT_FINGER_MOTION:
        input::handleFingerMove(w, ev.tfinger.fingerID, Vec2{ev.tfinger.x, ev.tfinger.y});
        break;
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        input::handleFingerUp(w, ev.tfinger.fingerID);
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        // Finger-up events for touches in progress may never arrive.
        input::clearTouchFingers(w);
        break;
    default:
        break;
    }
}

void mergeKeyboardInputSystem(World& w, const TickContext&) {
    int keyCount = 0;
    const bool* keys = SDL_GetKeyboardState(&keyCount);
    w.query<PlayerInputState, KeyboardBinding>().each([&](Entity, PlayerInputState& s, KeyboardBinding& k) {
        s.frame = mergeInputFrames(s.frame, readKeyboardFrame(keys, keyCount, k.scheme));
    });
}

void mergeGamepadInputSystem(World& w, const TickContext&) {
    // Read each connected pad once, then hand the frames to the bound players.
    std::array<InputFrame, kMaxGamepads> frames{};
    std::array<bool, kMaxGamepads> connected{};
    w.query<GamepadDevice>().each([&](Entity, GamepadDevice& d) {
        SDL_Gamepad* pad = SDL_GetGamepadFromID(static_cast<SDL_JoystickID>(d.joystickId));
        if (pad != nullptr && d.slot < kMaxGamepads) {
            frames[d.slot] = readGamepadFrame(readGamepadSnapshot(pad));
            connected[d.slot] = true;
        }
    });
    w.query<PlayerInputState, GamepadBinding>().each([&](Entity, PlayerInputState& s, GamepadBinding& g) {
        if (g.slot < kMaxGamepads && connected[g.slot]) {
            s.frame = mergeInputFrames(s.frame, frames[g.slot]);
        }
    });
}

void addInputSystems(ecs::Scheduler& s) {
    using ecs::Phase;
    s.add(Phase::Input, "ClearPlayerInput", &input::clearPlayerInputSystem);
    s.add(Phase::Input, "MergeKeyboardInput", &mergeKeyboardInputSystem);
    s.add(Phase::Input, "MergeGamepadInput", &mergeGamepadInputSystem);
    s.add(Phase::Input, "UpdateTouchStick", &input::updateTouchStickSystem);
    s.add(Phase::Input, "UpdateTouchButton", &input::updateTouchButtonSystem);
    s.add(Phase::Input, "MergeTouchInput", &input::mergeTouchInputSystem);
}

void closeGamepads(World& w) {
    FixedVector<Entity, kMaxGamepads> doomed;
    w.query<GamepadDevice>().each([&](Entity e, GamepadDevice& d) {
        SDL_CloseGamepad(SDL_GetGamepadFromID(static_cast<SDL_JoystickID>(d.joystickId)));
        if (!doomed.isFull()) doomed.push_back(e);
    });
    for (const Entity e : doomed) {
        w.destroy(e);
    }
}

} // namespace nuts_bolts::platform
