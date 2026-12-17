#include "app/screen_input.hpp"

#include <cmath>
#include <cstddef>
#include <vector>

#include "input/input_components.hpp"
#include "platform/input_devices.hpp"

namespace nuts_bolts::app {

namespace {

// Pushes one finger event the way a real touch screen would (normalized window coordinates),
// so scripted runs exercise SDL's coordinate conversion, the touch systems and the overlay.
void PushFinger(SDL_EventType type, SDL_FingerID id, nuts_bolts::Vec2 pos) {
    SDL_Event ev{};
    ev.type = type;
    ev.tfinger.touchID = 1;
    ev.tfinger.fingerID = id;
    ev.tfinger.x = pos.x / static_cast<nuts_bolts::f32>(WINDOW_WIDTH);
    ev.tfinger.y = pos.y / static_cast<nuts_bolts::f32>(WINDOW_HEIGHT);
    ev.tfinger.pressure = 1.0f;
    SDL_PushEvent(&ev);
}

} // namespace

InputContext::InputContext(const input::TouchLayout& layout) {
    input::RegisterInputComponents(world);
    input::SpawnTouchControls(world, layout);
    input::SpawnLocalPlayers(world, LOCAL_PLAYERS, platform::KEYBOARD_SCHEME_COUNT);
    // Only 1P starts with a gamepad (slot 0); the others get one when they join.
    std::vector<ecs::Entity> padless;
    world.Query<input::LocalPlayer, input::GamepadBinding>().Each(
        [&](ecs::Entity e, input::LocalPlayer& p, input::GamepadBinding&) {
            if (p.index != 0) {
                padless.push_back(e);
            }
        });
    for (const ecs::Entity e : padless) {
        world.Remove<input::GamepadBinding>(e);
    }
    platform::AddInputSystems(scheduler);
}

void BindGamepad(InputContext& input, u32 player, u8 slot) {
    ecs::World& w = input.world;
    std::vector<ecs::Entity> holders;
    ecs::Entity target{};
    w.Query<input::LocalPlayer>().Each([&](ecs::Entity e, input::LocalPlayer& p) {
        if (p.index == player) {
            target = e;
        }
        const input::GamepadBinding* g = w.Get<input::GamepadBinding>(e);
        if (g != nullptr && (g->slot == slot || p.index == player)) {
            holders.push_back(e);
        }
    });
    for (const ecs::Entity e : holders) {
        w.Remove<input::GamepadBinding>(e);
    }
    if (w.IsAlive(target)) {
        w.Add<input::GamepadBinding>(target, input::GamepadBinding{slot});
    }
}

int FindPadPlayer(InputContext& input, u8 slot) {
    int player = -1;
    input.world.Query<input::LocalPlayer, input::GamepadBinding>().Each(
        [&](ecs::Entity, input::LocalPlayer& p, input::GamepadBinding& g) {
            if (g.slot == slot) {
                player = p.index;
            }
        });
    return player;
}

int FindConnectedPad(InputContext& input, u32 n) {
    u32 mask = 0;
    input.world.Query<input::GamepadDevice>().Each(
        [&](ecs::Entity, input::GamepadDevice& d) { mask |= d.slot < 32 ? 1u << d.slot : 0u; });
    for (int slot = 0; slot < 32; ++slot) {
        if ((mask & (1u << slot)) != 0 && n-- == 0) {
            return slot;
        }
    }
    return -1;
}

InputContext::~InputContext() {
    platform::CloseGamepads(world);
}

std::array<InputFrame, PLAYERS> InputContext::SampleInput() {
    scheduler.Tick(world, ecs::TickContext{frame++, 0.0f, {}});
    std::array<InputFrame, PLAYERS> frames{};
    input::CollectInputFrames(world, frames);
    return frames;
}

void HandleEvent(void* user, const SDL_Event& ev) {
    EventSink& sink = *static_cast<EventSink*>(user);
    nuts_bolts::platform::HandleInputEvent(sink.input.world, ev);
    ScreenInput& s = sink.screen;
    switch (ev.type) {
    case SDL_EVENT_MOUSE_MOTION:
        s.pointer = nuts_bolts::Vec2{ev.motion.x, ev.motion.y};
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        s.pointer = nuts_bolts::Vec2{ev.button.x, ev.button.y};
        if ((ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT) &&
            s.clicks.size() < MAX_CLICKS_PER_FRAME) {
            s.clicks.push_back(ScreenInput::Click{s.pointer, ev.button.button == SDL_BUTTON_RIGHT});
        }
        break;
    case SDL_EVENT_KEY_DOWN:
        if (ev.key.repeat) {
            break;
        }
        s.isConfirmPressed = s.isConfirmPressed || ev.key.scancode == SDL_SCANCODE_RETURN ||
                             ev.key.scancode == SDL_SCANCODE_KP_ENTER;
        s.isRemovePressed = s.isRemovePressed || ev.key.scancode == SDL_SCANCODE_DELETE ||
                            ev.key.scancode == SDL_SCANCODE_BACKSPACE;
        s.browse +=
            ev.key.scancode == SDL_SCANCODE_RIGHT ? 1 : (ev.key.scancode == SDL_SCANCODE_LEFT ? -1 : 0);
        s.isMutePressed = s.isMutePressed || (ev.key.scancode == SDL_SCANCODE_M && !ev.key.repeat);
        if ((ev.key.mod & SDL_KMOD_CTRL) != 0) {
            s.isCopyPressed = s.isCopyPressed || ev.key.scancode == SDL_SCANCODE_C;
            s.isPastePressed = s.isPastePressed || ev.key.scancode == SDL_SCANCODE_V;
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_START) {
            // Which pad: one that plays confirms; one that does not yet asks to join.
            sink.input.world.Query<input::GamepadDevice>().Each([&](ecs::Entity, input::GamepadDevice& d) {
                if (d.joystickId == static_cast<u32>(ev.gbutton.which) && d.slot < 8) {
                    s.startedPads = static_cast<u8>(s.startedPads | (1u << d.slot));
                }
            });
        }
        break;
    default:
        break;
    }
}

void PushRecordedTouches(const nuts_bolts::input::TouchLayout& layout, int frame) {
    const nuts_bolts::Vec2 stickStart{220.0f, 520.0f};
    if (frame == 10) PushFinger(SDL_EVENT_FINGER_DOWN, 1, stickStart);
    if (frame > 10) {
        const nuts_bolts::f32 a = static_cast<nuts_bolts::f32>(frame - 10) * 0.035f;
        PushFinger(SDL_EVENT_FINGER_MOTION, 1,
                   stickStart + nuts_bolts::Vec2{70.0f * std::cos(a), 70.0f * std::sin(a)});
    }
    if (frame == 60 || frame == 300) PushFinger(SDL_EVENT_FINGER_DOWN, 2, layout.buttons[0].center);
    if (frame == 150 || frame == 360) PushFinger(SDL_EVENT_FINGER_UP, 2, layout.buttons[0].center);
    if (frame == 200) PushFinger(SDL_EVENT_FINGER_DOWN, 4, layout.buttons[1].center);
    if (frame == 260) PushFinger(SDL_EVENT_FINGER_UP, 4, layout.buttons[1].center);
    if (frame >= 90) {
        const int k = (frame - 90) / 30;
        const nuts_bolts::Vec2 position = layout.buttons[static_cast<std::size_t>(2 + k % 4)].center;
        if ((frame - 90) % 30 == 0) PushFinger(SDL_EVENT_FINGER_DOWN, 3, position);
        if ((frame - 90) % 30 == 20) PushFinger(SDL_EVENT_FINGER_UP, 3, position);
    }
}

} // namespace nuts_bolts::app
