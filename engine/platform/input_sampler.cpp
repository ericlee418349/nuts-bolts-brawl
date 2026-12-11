#include "platform/input_sampler.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace po {

namespace {

struct KeyScheme {
    SDL_Scancode left, right, up, down;
    SDL_Scancode jump, pick;
    std::array<SDL_Scancode, kActionButtonCount> actions;
};

constexpr std::array<KeyScheme, kKeyboardSchemeCount> kSchemes{{
    {SDL_SCANCODE_A,
     SDL_SCANCODE_D,
     SDL_SCANCODE_W,
     SDL_SCANCODE_S,
     SDL_SCANCODE_W,
     SDL_SCANCODE_S,
     {SDL_SCANCODE_Q, SDL_SCANCODE_E, SDL_SCANCODE_R, SDL_SCANCODE_F}},
    {SDL_SCANCODE_J,
     SDL_SCANCODE_L,
     SDL_SCANCODE_I,
     SDL_SCANCODE_K,
     SDL_SCANCODE_I,
     SDL_SCANCODE_K,
     {SDL_SCANCODE_U, SDL_SCANCODE_O, SDL_SCANCODE_P, SDL_SCANCODE_SEMICOLON}},
    {SDL_SCANCODE_LEFT,
     SDL_SCANCODE_RIGHT,
     SDL_SCANCODE_UP,
     SDL_SCANCODE_DOWN,
     SDL_SCANCODE_UP,
     SDL_SCANCODE_DOWN,
     {SDL_SCANCODE_KP_1, SDL_SCANCODE_KP_2, SDL_SCANCODE_KP_3, SDL_SCANCODE_KP_0}},
}};

constexpr f32 kStickDeadZone = 0.2f;
constexpr f32 kTriggerThreshold = 0.5f;

bool keyDown(const bool* keys, int keyCount, SDL_Scancode sc) {
    const int i = static_cast<int>(sc);
    return i < keyCount && keys[i];
}

void setIf(u8& bits, bool on, u8 mask) {
    if (on) bits = static_cast<u8>(bits | mask);
}

i8 digitalAxis(bool negative, bool positive) {
    return static_cast<i8>((positive ? kAxisMax : 0) - (negative ? kAxisMax : 0));
}

} // namespace

InputFrame keyboardFrame(const bool* keys, int keyCount, u32 scheme) {
    if (keys == nullptr || scheme >= kKeyboardSchemeCount) {
        return {};
    }
    const KeyScheme& s = kSchemes[scheme];
    InputFrame f;
    f.moveX = digitalAxis(keyDown(keys, keyCount, s.left), keyDown(keys, keyCount, s.right));
    f.moveY = digitalAxis(keyDown(keys, keyCount, s.down), keyDown(keys, keyCount, s.up));
    u8 b = 0;
    setIf(b, keyDown(keys, keyCount, s.jump), kButtonJump);
    setIf(b, keyDown(keys, keyCount, s.pick), kButtonPick);
    for (int i = 0; i < kActionButtonCount; ++i) {
        setIf(b, keyDown(keys, keyCount, s.actions[static_cast<std::size_t>(i)]), actionButton(i));
    }
    f.buttons = b;
    return f;
}

InputFrame gamepadFrame(const GamepadSnapshot& pad) {
    InputFrame f;
    // Radial dead zone, rescaled so movement starts at 0 just outside it.
    const f32 len = std::sqrt(pad.leftX * pad.leftX + pad.leftY * pad.leftY);
    if (len > kStickDeadZone) {
        const f32 scale = std::min(1.0f, (len - kStickDeadZone) / (1.0f - kStickDeadZone)) / len;
        f.moveX = axisFromFloat(pad.leftX * scale);
        f.moveY = axisFromFloat(-pad.leftY * scale); // SDL +y is down
    }
    f = merge(
        f, InputFrame{digitalAxis(pad.dpadLeft, pad.dpadRight), digitalAxis(pad.dpadDown, pad.dpadUp), 0, 0});

    u8 b = 0;
    setIf(b, pad.leftShoulder || pad.rightShoulder || pad.rightTrigger > kTriggerThreshold, kButtonJump);
    setIf(b, pad.leftTrigger > kTriggerThreshold, kButtonPick);
    setIf(b, pad.south, kButtonAction1);
    setIf(b, pad.east, kButtonAction2);
    setIf(b, pad.west, kButtonAction3);
    setIf(b, pad.north, kButtonAction4);
    f.buttons = b;
    return f;
}

InputSampler::InputSampler(const input::TouchLayout& touchLayout) : touch_(touchLayout) {}

InputSampler::~InputSampler() {
    for (SDL_Gamepad* pad : pads_) {
        if (pad != nullptr) {
            SDL_CloseGamepad(pad);
        }
    }
}

void InputSampler::handleEvent(const SDL_Event& ev) {
    switch (ev.type) {
    case SDL_EVENT_GAMEPAD_ADDED:
        for (SDL_Gamepad*& slot : pads_) {
            if (slot == nullptr) {
                slot = SDL_OpenGamepad(ev.gdevice.which);
                break;
            }
        }
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        for (SDL_Gamepad*& slot : pads_) {
            if (slot != nullptr && SDL_GetGamepadID(slot) == ev.gdevice.which) {
                SDL_CloseGamepad(slot);
                slot = nullptr;
            }
        }
        break;
    case SDL_EVENT_FINGER_DOWN:
        touchSeen_ = true;
        touch_.fingerDown(ev.tfinger.fingerID, Vec2{ev.tfinger.x, ev.tfinger.y});
        break;
    case SDL_EVENT_FINGER_MOTION:
        touch_.fingerMove(ev.tfinger.fingerID, Vec2{ev.tfinger.x, ev.tfinger.y});
        break;
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED:
        touch_.fingerUp(ev.tfinger.fingerID);
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        // Finger-up events for touches in progress may never arrive.
        touch_.reset();
        break;
    default:
        break;
    }
}

InputFrame InputSampler::sample(u32 player) const {
    if (player >= kMaxLocalPlayers) {
        return {};
    }
    int keyCount = 0;
    const bool* keys = SDL_GetKeyboardState(&keyCount);
    InputFrame f = keyboardFrame(keys, keyCount, player);

    if (SDL_Gamepad* pad = pads_[player]; pad != nullptr) {
        constexpr f32 kAxisScale = 1.0f / 32767.0f;
        GamepadSnapshot s;
        s.leftX = static_cast<f32>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTX)) * kAxisScale;
        s.leftY = static_cast<f32>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFTY)) * kAxisScale;
        s.leftTrigger = static_cast<f32>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_LEFT_TRIGGER)) * kAxisScale;
        s.rightTrigger =
            static_cast<f32>(SDL_GetGamepadAxis(pad, SDL_GAMEPAD_AXIS_RIGHT_TRIGGER)) * kAxisScale;
        s.south = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_SOUTH);
        s.east = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_EAST);
        s.west = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_WEST);
        s.north = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_NORTH);
        s.leftShoulder = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER);
        s.rightShoulder = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER);
        s.dpadUp = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_UP);
        s.dpadDown = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_DOWN);
        s.dpadLeft = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_LEFT);
        s.dpadRight = SDL_GetGamepadButton(pad, SDL_GAMEPAD_BUTTON_DPAD_RIGHT);
        f = merge(f, gamepadFrame(s));
    }

    if (player == 0) {
        f = merge(f, touch_.sample());
    }
    return f;
}

} // namespace po
