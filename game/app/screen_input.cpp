#include "app/screen_input.hpp"

#include <cmath>
#include <cstddef>
#include <vector>

#include "input/input_components.hpp"
#include "platform/input_devices.hpp"

namespace prosthetic::app {

namespace {

// Pushes one finger event the way a real touch screen would (normalized window coordinates),
// so scripted runs exercise SDL's coordinate conversion, the touch systems and the overlay.
void pushFinger(SDL_EventType type, SDL_FingerID id, prosthetic::Vec2 pos) {
    SDL_Event ev{};
    ev.type = type;
    ev.tfinger.touchID = 1;
    ev.tfinger.fingerID = id;
    ev.tfinger.x = pos.x / static_cast<prosthetic::f32>(kWindowW);
    ev.tfinger.y = pos.y / static_cast<prosthetic::f32>(kWindowH);
    ev.tfinger.pressure = 1.0f;
    SDL_PushEvent(&ev);
}

} // namespace

InputContext::InputContext(const input::TouchLayout& layout) {
    input::registerInputComponents(world);
    input::spawnTouchControls(world, layout);
    input::spawnLocalPlayers(world, kLocalPlayers, platform::kKeyboardSchemeCount);
    // Only 1P starts with a gamepad (slot 0); the others get one when they join.
    std::vector<ecs::Entity> padless;
    world.query<input::LocalPlayer, input::GamepadBinding>().each(
        [&](ecs::Entity e, input::LocalPlayer& p, input::GamepadBinding&) {
            if (p.index != 0) {
                padless.push_back(e);
            }
        });
    for (const ecs::Entity e : padless) {
        world.remove<input::GamepadBinding>(e);
    }
    platform::addInputSystems(scheduler);
}

void bindPad(InputContext& input, u32 player, u8 slot) {
    ecs::World& w = input.world;
    std::vector<ecs::Entity> holders;
    ecs::Entity target{};
    w.query<input::LocalPlayer>().each([&](ecs::Entity e, input::LocalPlayer& p) {
        if (p.index == player) {
            target = e;
        }
        const input::GamepadBinding* g = w.get<input::GamepadBinding>(e);
        if (g != nullptr && (g->slot == slot || p.index == player)) {
            holders.push_back(e);
        }
    });
    for (const ecs::Entity e : holders) {
        w.remove<input::GamepadBinding>(e);
    }
    if (w.alive(target)) {
        w.add<input::GamepadBinding>(target, input::GamepadBinding{slot});
    }
}

int padPlayer(InputContext& input, u8 slot) {
    int player = -1;
    input.world.query<input::LocalPlayer, input::GamepadBinding>().each(
        [&](ecs::Entity, input::LocalPlayer& p, input::GamepadBinding& g) {
            if (g.slot == slot) {
                player = p.index;
            }
        });
    return player;
}

int connectedPad(InputContext& input, u32 n) {
    u32 mask = 0;
    input.world.query<input::GamepadDevice>().each(
        [&](ecs::Entity, input::GamepadDevice& d) { mask |= d.slot < 32 ? 1u << d.slot : 0u; });
    for (int slot = 0; slot < 32; ++slot) {
        if ((mask & (1u << slot)) != 0 && n-- == 0) {
            return slot;
        }
    }
    return -1;
}

InputContext::~InputContext() {
    platform::closeGamepads(world);
}

std::array<InputFrame, kPlayers> InputContext::sample() {
    scheduler.tick(world, ecs::TickContext{frame++, 0.0f, {}});
    std::array<InputFrame, kPlayers> frames{};
    input::collectInputFrames(world, frames);
    return frames;
}

void handleEvent(void* user, const SDL_Event& ev) {
    EventSink& sink = *static_cast<EventSink*>(user);
    prosthetic::platform::handleInputEvent(sink.input.world, ev);
    ScreenInput& s = sink.screen;
    switch (ev.type) {
    case SDL_EVENT_MOUSE_MOTION:
        s.pointer = prosthetic::Vec2{ev.motion.x, ev.motion.y};
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        s.pointer = prosthetic::Vec2{ev.button.x, ev.button.y};
        if ((ev.button.button == SDL_BUTTON_LEFT || ev.button.button == SDL_BUTTON_RIGHT) &&
            s.clicks.size() < kMaxClicksPerFrame) {
            s.clicks.push_back(ScreenInput::Click{s.pointer, ev.button.button == SDL_BUTTON_RIGHT});
        }
        break;
    case SDL_EVENT_KEY_DOWN:
        if (ev.key.repeat) {
            break;
        }
        s.confirm =
            s.confirm || ev.key.scancode == SDL_SCANCODE_RETURN || ev.key.scancode == SDL_SCANCODE_KP_ENTER;
        s.remove =
            s.remove || ev.key.scancode == SDL_SCANCODE_DELETE || ev.key.scancode == SDL_SCANCODE_BACKSPACE;
        s.browse +=
            ev.key.scancode == SDL_SCANCODE_RIGHT ? 1 : (ev.key.scancode == SDL_SCANCODE_LEFT ? -1 : 0);
        s.mute = s.mute || (ev.key.scancode == SDL_SCANCODE_M && !ev.key.repeat);
        if ((ev.key.mod & SDL_KMOD_CTRL) != 0) {
            s.copy = s.copy || ev.key.scancode == SDL_SCANCODE_C;
            s.paste = s.paste || ev.key.scancode == SDL_SCANCODE_V;
        }
        break;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (ev.gbutton.button == SDL_GAMEPAD_BUTTON_START) {
            // Which pad: one that plays confirms; one that does not yet asks to join.
            sink.input.world.query<input::GamepadDevice>().each([&](ecs::Entity, input::GamepadDevice& d) {
                if (d.joystickId == static_cast<u32>(ev.gbutton.which) && d.slot < 8) {
                    s.startPads = static_cast<u8>(s.startPads | (1u << d.slot));
                }
            });
        }
        break;
    default:
        break;
    }
}

void pushRecordedTouches(const prosthetic::input::TouchLayout& layout, int frame) {
    const prosthetic::Vec2 stickStart{220.0f, 520.0f};
    if (frame == 10) pushFinger(SDL_EVENT_FINGER_DOWN, 1, stickStart);
    if (frame > 10) {
        const prosthetic::f32 a = static_cast<prosthetic::f32>(frame - 10) * 0.035f;
        pushFinger(SDL_EVENT_FINGER_MOTION, 1,
                   stickStart + prosthetic::Vec2{70.0f * std::cos(a), 70.0f * std::sin(a)});
    }
    if (frame == 60 || frame == 300) pushFinger(SDL_EVENT_FINGER_DOWN, 2, layout.buttons[0].center);
    if (frame == 150 || frame == 360) pushFinger(SDL_EVENT_FINGER_UP, 2, layout.buttons[0].center);
    if (frame == 200) pushFinger(SDL_EVENT_FINGER_DOWN, 4, layout.buttons[1].center);
    if (frame == 260) pushFinger(SDL_EVENT_FINGER_UP, 4, layout.buttons[1].center);
    if (frame >= 90) {
        const int k = (frame - 90) / 30;
        const prosthetic::Vec2 at = layout.buttons[static_cast<std::size_t>(2 + k % 4)].center;
        if ((frame - 90) % 30 == 0) pushFinger(SDL_EVENT_FINGER_DOWN, 3, at);
        if ((frame - 90) % 30 == 20) pushFinger(SDL_EVENT_FINGER_UP, 3, at);
    }
}

} // namespace prosthetic::app
