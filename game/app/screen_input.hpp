#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <vector>

#include "app/app_config.hpp"
#include "core/input_frame.hpp"
#include "core/math.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "input/touch_systems.hpp"

namespace nuts_bolts::app {

// The input World: local players, their device bindings, connected gamepads, fingers and
// the on-screen controls are entities; device and touch systems turn them into one InputFrame
// per player each rendered frame. Separate from the simulation World, which only receives
// the resulting frames, so recordings and replays never depend on devices.
struct InputContext {
    ecs::World world;
    ecs::Scheduler scheduler;
    u64 frame = 0;

    explicit InputContext(const input::TouchLayout& layout);
    ~InputContext();
    InputContext(const InputContext&) = delete;
    InputContext& operator=(const InputContext&) = delete;

    std::array<InputFrame, PLAYERS> SampleInput();
};

// Gives player the gamepad in slot (taking it from 1P, who only holds the first pad while
// nobody else plays). Rebinding is changing GamepadBinding components.
void BindGamepad(InputContext& input, u32 player, u8 slot);
// The player the gamepad in slot drives, or -1.
int FindPadPlayer(InputContext& input, u8 slot);
// The slot of the n-th connected gamepad (in slot order), or -1.
int FindConnectedPad(InputContext& input, u32 n);

// What the person did to the screen itself while events were pumped: clicks on the controls
// drawn last frame and the screen shortcuts. GameScreen::handle turns it into commands after
// the pump, before the frame's steps.
struct ScreenInput {
    struct Click {
        nuts_bolts::Vec2 position;
        bool isRight;
    };
    std::vector<Click> clicks;
    nuts_bolts::Vec2 pointer{-1.0f, -1.0f}; // render coordinates; kept between frames
    bool isConfirmPressed = false;          // Enter, or a gamepad's Start: start building, ready, play again
    bool isRemovePressed = false;           // Delete or Backspace: the selected part
    int browse = 0;                         // Left / right arrows: another card on the contest card screen
    bool isMutePressed = false;             // M: sound off / on
    bool isCopyPressed = false;             // Ctrl+C: the design's blueprint code to the clipboard
    bool isPastePressed = false;            // Ctrl+V: build the blueprint code on the clipboard
    u8 startedPads = 0;                     // a bit per gamepad slot that pressed Start

    ScreenInput() { clicks.reserve(MAX_CLICKS_PER_FRAME); }
    void Reset() {
        clicks.clear();
        isConfirmPressed = isRemovePressed = isMutePressed = isCopyPressed = isPastePressed = false;
        startedPads = 0;
        browse = 0;
    }
};

// The device input and the screen input, both fed from one event pump.
struct EventSink {
    InputContext& input;
    ScreenInput screen;
};

// The SDL event callback for Window::PumpEvents: user is an EventSink.
void HandleEvent(void* user, const SDL_Event& ev);

// Animated touches for --record: the stick finger circles, jump is held in two bursts, pick is
// held once, and the four action buttons are tapped in turn. A pure function of the frame.
void PushRecordedTouches(const input::TouchLayout& layout, int frame);

} // namespace nuts_bolts::app
