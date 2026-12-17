#include <catch2/catch_test_macros.hpp>

#include <SDL3/SDL.h>

#include <array>

#include "Core/InputFrame.hpp"
#include "Platform/InputDevices.hpp"

using nuts_bolts::InputFrame;
using nuts_bolts::platform::GamepadSnapshot;

TEST_CASE("InputFrame stays 4 bytes and compares by value", "[input]") {
    STATIC_REQUIRE(sizeof(InputFrame) == 4);
    STATIC_REQUIRE(InputFrame{1, 2, 3, 0} == InputFrame{1, 2, 3, 0});
}

TEST_CASE("held and pressed read button bits", "[input]") {
    const InputFrame prev{0, 0, nuts_bolts::ButtonJump, 0};
    const InputFrame now{0, 0,
                         static_cast<nuts_bolts::u8>(nuts_bolts::ButtonJump | nuts_bolts::ButtonAction3), 0};
    REQUIRE(nuts_bolts::IsHeld(now, nuts_bolts::ButtonJump));
    REQUIRE_FALSE(
        nuts_bolts::IsJustPressed(now, prev, nuts_bolts::ButtonJump)); // still held, not a new press
    REQUIRE(nuts_bolts::IsJustPressed(now, prev, nuts_bolts::ButtonAction3));
    REQUIRE(nuts_bolts::GetActionButton(0) == nuts_bolts::ButtonAction1);
    REQUIRE(nuts_bolts::GetActionButton(3) == nuts_bolts::ButtonAction4);
}

TEST_CASE("AxisFromFloat clamps and rounds", "[input]") {
    STATIC_REQUIRE(nuts_bolts::AxisFromFloat(0.0f) == 0);
    STATIC_REQUIRE(nuts_bolts::AxisFromFloat(1.0f) == 127);
    STATIC_REQUIRE(nuts_bolts::AxisFromFloat(-1.0f) == -127);
    STATIC_REQUIRE(nuts_bolts::AxisFromFloat(5.0f) == 127);
    STATIC_REQUIRE(nuts_bolts::AxisFromFloat(-5.0f) == -127);
    STATIC_REQUIRE(nuts_bolts::AxisFromFloat(0.5f) == 64);
    STATIC_REQUIRE(nuts_bolts::AxisFromFloat(-0.5f) == -64);
}

TEST_CASE("MergeInputFrames ORs buttons and keeps the stronger axis", "[input]") {
    const InputFrame keyboard{127, 0, nuts_bolts::ButtonJump, 0};
    const InputFrame touch{-40, -90, nuts_bolts::ButtonPick, 0};
    const InputFrame m = nuts_bolts::MergeInputFrames(keyboard, touch);
    REQUIRE(m.moveX == 127);
    REQUIRE(m.moveY == -90);
    REQUIRE(m.buttons == (nuts_bolts::ButtonJump | nuts_bolts::ButtonPick));
    REQUIRE(nuts_bolts::MergeInputFrames(InputFrame{}, touch) ==
            InputFrame{-40, -90, nuts_bolts::ButtonPick, 0});
}

TEST_CASE("the keyboard scheme gives one player two keys for most controls", "[input]") {
    std::array<bool, SDL_SCANCODE_COUNT> keys{};
    keys[SDL_SCANCODE_D] = true;
    keys[SDL_SCANCODE_UP] = true;
    keys[SDL_SCANCODE_SPACE] = true;
    keys[SDL_SCANCODE_K] = true;
    keys[SDL_SCANCODE_4] = true;
    const InputFrame f =
        nuts_bolts::platform::ReadKeyboardFrame(keys.data(), static_cast<int>(keys.size()), 0);
    REQUIRE(f.moveX == 127);
    REQUIRE(f.moveY == 127); // up is not jump
    REQUIRE(f.buttons == (nuts_bolts::ButtonJump | nuts_bolts::ButtonAction2 | nuts_bolts::ButtonAction4));

    keys = {};
    keys[SDL_SCANCODE_LEFT] = true;
    keys[SDL_SCANCODE_RSHIFT] = true;
    keys[SDL_SCANCODE_1] = true;
    const InputFrame g =
        nuts_bolts::platform::ReadKeyboardFrame(keys.data(), static_cast<int>(keys.size()), 0);
    REQUIRE(g.moveX == -127);
    REQUIRE(g.moveY == 0);
    REQUIRE(g.buttons == (nuts_bolts::ButtonPick | nuts_bolts::ButtonAction1));

    keys = {};
    keys[SDL_SCANCODE_A] = true; // both ways at once cancel
    keys[SDL_SCANCODE_RIGHT] = true;
    REQUIRE(nuts_bolts::platform::ReadKeyboardFrame(keys.data(), static_cast<int>(keys.size()), 0).moveX ==
            0);
}

TEST_CASE("ReadKeyboardFrame tolerates missing state and bad schemes", "[input]") {
    std::array<bool, 4> tiny{true, true, true, true}; // shorter than any scheme's scancodes
    REQUIRE(nuts_bolts::platform::ReadKeyboardFrame(nullptr, 0, 0) == InputFrame{});
    REQUIRE(nuts_bolts::platform::ReadKeyboardFrame(tiny.data(), static_cast<int>(tiny.size()), 0) ==
            InputFrame{});
    REQUIRE(nuts_bolts::platform::ReadKeyboardFrame(tiny.data(), static_cast<int>(tiny.size()),
                                                    nuts_bolts::platform::KEYBOARD_SCHEME_COUNT) ==
            InputFrame{});
}

TEST_CASE("gamepad stick has a dead zone and inverts y", "[input]") {
    GamepadSnapshot pad;
    pad.leftX = 0.15f; // inside the 0.2 dead zone
    REQUIRE(nuts_bolts::platform::ReadGamepadFrame(pad).moveX == 0);

    pad.leftX = 0.0f;
    pad.leftY = -1.0f; // SDL: pushed up
    const InputFrame up = nuts_bolts::platform::ReadGamepadFrame(pad);
    REQUIRE(up.moveX == 0);
    REQUIRE(up.moveY == 127);

    pad.leftY = 0.6f; // halfway between the dead zone and full deflection, pushed down
    REQUIRE(nuts_bolts::platform::ReadGamepadFrame(pad).moveY == -64);
}

TEST_CASE("gamepad buttons, triggers and d-pad", "[input]") {
    GamepadSnapshot pad;
    pad.isSouthDown = true;
    pad.isNorthDown = true;
    pad.rightTrigger = 0.9f;
    pad.leftTrigger = 0.3f; // below the threshold
    pad.isDpadLeftDown = true;
    const InputFrame f = nuts_bolts::platform::ReadGamepadFrame(pad);
    REQUIRE(f.buttons == (nuts_bolts::ButtonAction1 | nuts_bolts::ButtonAction4 | nuts_bolts::ButtonJump));
    REQUIRE(f.moveX == -127);

    pad = GamepadSnapshot{};
    pad.leftTrigger = 0.8f;
    pad.isLeftShoulderDown = true;
    REQUIRE(nuts_bolts::platform::ReadGamepadFrame(pad).buttons ==
            (nuts_bolts::ButtonPick | nuts_bolts::ButtonJump));
}
