#include <catch2/catch_test_macros.hpp>

#include <SDL3/SDL.h>

#include <array>

#include "core/input_frame.hpp"
#include "platform/input_devices.hpp"

using prosthetic::InputFrame;
using prosthetic::platform::GamepadSnapshot;

TEST_CASE("InputFrame stays 4 bytes and compares by value", "[input]") {
    STATIC_REQUIRE(sizeof(InputFrame) == 4);
    STATIC_REQUIRE(InputFrame{1, 2, 3, 0} == InputFrame{1, 2, 3, 0});
}

TEST_CASE("held and pressed read button bits", "[input]") {
    const InputFrame prev{0, 0, prosthetic::kButtonJump, 0};
    const InputFrame now{
        0, 0, static_cast<prosthetic::u8>(prosthetic::kButtonJump | prosthetic::kButtonAction3), 0};
    REQUIRE(prosthetic::held(now, prosthetic::kButtonJump));
    REQUIRE_FALSE(prosthetic::pressed(now, prev, prosthetic::kButtonJump)); // still held, not a new press
    REQUIRE(prosthetic::pressed(now, prev, prosthetic::kButtonAction3));
    REQUIRE(prosthetic::actionButton(0) == prosthetic::kButtonAction1);
    REQUIRE(prosthetic::actionButton(3) == prosthetic::kButtonAction4);
}

TEST_CASE("axisFromFloat clamps and rounds", "[input]") {
    STATIC_REQUIRE(prosthetic::axisFromFloat(0.0f) == 0);
    STATIC_REQUIRE(prosthetic::axisFromFloat(1.0f) == 127);
    STATIC_REQUIRE(prosthetic::axisFromFloat(-1.0f) == -127);
    STATIC_REQUIRE(prosthetic::axisFromFloat(5.0f) == 127);
    STATIC_REQUIRE(prosthetic::axisFromFloat(-5.0f) == -127);
    STATIC_REQUIRE(prosthetic::axisFromFloat(0.5f) == 64);
    STATIC_REQUIRE(prosthetic::axisFromFloat(-0.5f) == -64);
}

TEST_CASE("merge ORs buttons and keeps the stronger axis", "[input]") {
    const InputFrame keyboard{127, 0, prosthetic::kButtonJump, 0};
    const InputFrame touch{-40, -90, prosthetic::kButtonPick, 0};
    const InputFrame m = prosthetic::merge(keyboard, touch);
    REQUIRE(m.moveX == 127);
    REQUIRE(m.moveY == -90);
    REQUIRE(m.buttons == (prosthetic::kButtonJump | prosthetic::kButtonPick));
    REQUIRE(prosthetic::merge(InputFrame{}, touch) == InputFrame{-40, -90, prosthetic::kButtonPick, 0});
}

TEST_CASE("keyboard schemes map their own keys", "[input]") {
    std::array<bool, SDL_SCANCODE_COUNT> keys{};
    keys[SDL_SCANCODE_D] = true;
    keys[SDL_SCANCODE_W] = true;
    keys[SDL_SCANCODE_R] = true;
    keys[SDL_SCANCODE_LEFT] = true;
    keys[SDL_SCANCODE_KP_0] = true;

    const InputFrame p0 = prosthetic::platform::keyboardFrame(keys.data(), static_cast<int>(keys.size()), 0);
    REQUIRE(p0.moveX == 127);
    REQUIRE(p0.moveY == 127); // W is both up and jump
    REQUIRE(p0.buttons == (prosthetic::kButtonJump | prosthetic::kButtonAction3));

    const InputFrame p1 = prosthetic::platform::keyboardFrame(keys.data(), static_cast<int>(keys.size()), 1);
    REQUIRE(p1 == InputFrame{});

    const InputFrame p2 = prosthetic::platform::keyboardFrame(keys.data(), static_cast<int>(keys.size()), 2);
    REQUIRE(p2.moveX == -127);
    REQUIRE(p2.buttons == prosthetic::kButtonAction4);
}

TEST_CASE("keyboardFrame tolerates missing state and bad schemes", "[input]") {
    std::array<bool, 4> tiny{true, true, true, true}; // shorter than any scheme's scancodes
    REQUIRE(prosthetic::platform::keyboardFrame(nullptr, 0, 0) == InputFrame{});
    REQUIRE(prosthetic::platform::keyboardFrame(tiny.data(), static_cast<int>(tiny.size()), 0) ==
            InputFrame{});
    REQUIRE(prosthetic::platform::keyboardFrame(tiny.data(), static_cast<int>(tiny.size()),
                                                prosthetic::platform::kKeyboardSchemeCount) == InputFrame{});
}

TEST_CASE("gamepad stick has a dead zone and inverts y", "[input]") {
    GamepadSnapshot pad;
    pad.leftX = 0.15f; // inside the 0.2 dead zone
    REQUIRE(prosthetic::platform::gamepadFrame(pad).moveX == 0);

    pad.leftX = 0.0f;
    pad.leftY = -1.0f; // SDL: pushed up
    const InputFrame up = prosthetic::platform::gamepadFrame(pad);
    REQUIRE(up.moveX == 0);
    REQUIRE(up.moveY == 127);

    pad.leftY = 0.6f; // halfway between the dead zone and full deflection, pushed down
    REQUIRE(prosthetic::platform::gamepadFrame(pad).moveY == -64);
}

TEST_CASE("gamepad buttons, triggers and d-pad", "[input]") {
    GamepadSnapshot pad;
    pad.south = true;
    pad.north = true;
    pad.rightTrigger = 0.9f;
    pad.leftTrigger = 0.3f; // below the threshold
    pad.dpadLeft = true;
    const InputFrame f = prosthetic::platform::gamepadFrame(pad);
    REQUIRE(f.buttons == (prosthetic::kButtonAction1 | prosthetic::kButtonAction4 | prosthetic::kButtonJump));
    REQUIRE(f.moveX == -127);

    pad = GamepadSnapshot{};
    pad.leftTrigger = 0.8f;
    pad.leftShoulder = true;
    REQUIRE(prosthetic::platform::gamepadFrame(pad).buttons ==
            (prosthetic::kButtonPick | prosthetic::kButtonJump));
}
