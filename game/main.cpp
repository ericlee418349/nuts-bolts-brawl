#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <array>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <string>
#include <vector>

#include "core/fixed_step_clock.hpp"
#include "core/hash.hpp"
#include "core/input_frame.hpp"
#include "core/math.hpp"
#include "core/rng.hpp"
#include "core/types.hpp"
#include "draw.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "input/input_components.hpp"
#include "input/player_input.hpp"
#include "input/touch_systems.hpp"
#include "platform/input_devices.hpp"
#include "platform/sdl_context.hpp"
#include "platform/window.hpp"

namespace {

struct Pos {
    po::Vec2 value;
};
struct Vel {
    po::Vec2 value;
};
// Player-controlled entities carry po::input::PlayerInput (filled by readPlayerInputSystem).
using po::input::PlayerInput;
constexpr po::u32 kPlayers = po::input::kMaxLocalPlayers;

constexpr po::f64 kTickSeconds = 1.0 / 60.0;
constexpr int kMaxStepsPerFrame = 5;
constexpr int kDemoEntityCount = 256;
// Entities live in the square [-kArenaHalf, kArenaHalf)^2 and wrap around its edges.
constexpr po::f32 kArenaHalf = 100.0f;
constexpr int kWindowW = 1280;
constexpr int kWindowH = 720;
constexpr int kScreenshotFrame = 120;        // frame captured by --screenshot (2 s at 60 Hz)
constexpr po::f32 kPlayerSpeed = 60.0f;      // world units per second at full stick deflection
constexpr const char* kTitle = "義肢奧運會"; // user-facing string; sources are UTF-8

// Demo system: explicit Euler integration, pos += vel * dt.
void demoIntegrate(po::ecs::World& w, const po::ecs::TickContext& ctx) {
    w.query<Pos, Vel>().each([&](po::ecs::Entity, Pos& p, const Vel& v) { p.value += v.value * ctx.dt; });
}

// Demo system (PreSim): moves each player by its PlayerInput component. Holding jump
// doubles the speed. Reads input like any other component; never touches the tick's inputs.
void demoPlayerMove(po::ecs::World& w, const po::ecs::TickContext& ctx) {
    w.query<Pos, PlayerInput>().each([&](po::ecs::Entity, Pos& p, const PlayerInput& in) {
        const po::f32 speed = kPlayerSpeed * (po::held(in.now, po::kButtonJump) ? 2.0f : 1.0f);
        const po::Vec2 dir{po::axisToFloat(in.now.moveX), po::axisToFloat(in.now.moveY)};
        p.value += dir * (speed * ctx.dt);
    });
}

// Demo system: keeps every entity inside the arena by wrapping around its edges.
void demoWrap(po::ecs::World& w, const po::ecs::TickContext&) {
    w.query<Pos>().each([](po::ecs::Entity, Pos& p) {
        p.value.x = po::wrap(p.value.x, -kArenaHalf, kArenaHalf);
        p.value.y = po::wrap(p.value.y, -kArenaHalf, kArenaHalf);
    });
}

// World and Scheduler for the demo. Entities come from Pcg32(2026, 12), drawing per entity
// in this order: pos.x, pos.y, vel.x, vel.y. Positions are uniform in [-100, 100) and
// velocities uniform in [-10, 10) (world units and units per second). One PlayerInput entity per
// local player starts on a horizontal line through the arena centre.
struct Demo {
    po::ecs::World world;
    po::ecs::Scheduler scheduler;

    Demo() {
        world.registerComponent<Pos>("Pos");
        world.registerComponent<Vel>("Vel");
        world.registerComponent<PlayerInput>("PlayerInput");
        po::Pcg32 rng(2026, 12);
        for (int i = 0; i < kDemoEntityCount; ++i) {
            const po::f32 px = rng.nextFloat01() * 200.0f - 100.0f;
            const po::f32 py = rng.nextFloat01() * 200.0f - 100.0f;
            const po::f32 vx = rng.nextFloat01() * 20.0f - 10.0f;
            const po::f32 vy = rng.nextFloat01() * 20.0f - 10.0f;
            world.spawnWith(Pos{{px, py}}, Vel{{vx, vy}});
        }
        for (po::u32 i = 0; i < kPlayers; ++i) {
            const po::f32 x = -45.0f + 30.0f * static_cast<po::f32>(i);
            world.spawnWith(Pos{{x, 0.0f}}, PlayerInput{static_cast<po::u8>(i), {}, {}});
        }
        scheduler.add(po::ecs::Phase::Input, "readPlayerInput", &po::input::readPlayerInputSystem);
        scheduler.add(po::ecs::Phase::PreSim, "demoPlayerMove", &demoPlayerMove);
        scheduler.add(po::ecs::Phase::Physics, "demoIntegrate", &demoIntegrate);
        scheduler.add(po::ecs::Phase::PostSim, "demoWrap", &demoWrap);
    }

    void runTick(po::u64 tick, std::span<const po::InputFrame> inputs) {
        scheduler.tick(world, po::ecs::TickContext{tick, static_cast<po::f32>(kTickSeconds), inputs});
    }

    // Hashes every Pos in query iteration order.
    po::u64 hashPositions() {
        po::Fnv1a64 h;
        world.query<Pos>().each([&](po::ecs::Entity, Pos& p) {
            h.value(p.value.x);
            h.value(p.value.y);
        });
        return h.digest();
    }
};

// Scripted input for runs without a human (headless and --screenshot): player 0 steers
// through the eight directions, changing every 30 ticks, and holds jump in alternate 45-tick
// windows. A pure function of the tick, so these runs stay reproducible.
std::array<po::InputFrame, kPlayers> scriptedInput(po::u64 tick) {
    constexpr std::array<std::array<po::i8, 2>, 8> kDirs{
        {{127, 0}, {90, 90}, {0, 127}, {-90, 90}, {-127, 0}, {-90, -90}, {0, -127}, {90, -90}}};
    const auto& d = kDirs[static_cast<std::size_t>((tick / 30) % kDirs.size())];
    std::array<po::InputFrame, kPlayers> frames{};
    frames[0] = po::InputFrame{d[0], d[1],
                               (tick / 45) % 2 == 1 ? static_cast<po::u8>(po::kButtonJump) : po::u8{0}, 0};
    return frames;
}

int runHeadless(po::u64 ticks) {
    Demo demo;
    po::FixedStepClock clock(kTickSeconds, kMaxStepsPerFrame);
    po::u64 digest = 0;
    for (po::u64 i = 0; i < ticks; ++i) {
        // Feed exactly one tick of time per frame so every frame runs one step.
        const int steps = clock.advance(kTickSeconds);
        for (int s = 0; s < steps; ++s) {
            const po::u64 tick = clock.tickCount() - 1;
            const auto inputs = scriptedInput(tick);
            demo.runTick(tick, inputs);
            digest = demo.hashPositions();
        }
    }
    // Report the ticks actually simulated, not the ticks requested.
    std::printf("ticks=%llu hash=%016llx\n", static_cast<unsigned long long>(clock.tickCount()),
                static_cast<unsigned long long>(digest));
    if (clock.tickCount() != ticks) {
        std::fprintf(stderr, "po_game: simulated %llu ticks, expected %llu\n",
                     static_cast<unsigned long long>(clock.tickCount()),
                     static_cast<unsigned long long>(ticks));
        return 1;
    }
    return 0;
}

// World-to-screen mapping: the arena fills 90% of the window height, +y up.
po::Vec2 toScreen(po::Vec2 world) {
    constexpr po::f32 kScale = (kWindowH * 0.9f) / (2.0f * kArenaHalf); // pixels per world unit
    return po::Vec2{kWindowW * 0.5f + world.x * kScale, kWindowH * 0.5f - world.y * kScale};
}

// Draws the arena, every drifting entity as a small square and each player as a larger one.
// The rect buffer is reserved once by the caller, so steady-state frames do not allocate.
void renderDemo(SDL_Renderer* r, po::ecs::World& world, std::vector<SDL_FRect>& rects) {
    SDL_SetRenderDrawColor(r, 0x1b, 0x1f, 0x2a, 0xff);
    SDL_RenderClear(r);

    const po::Vec2 topLeft = toScreen(po::Vec2{-kArenaHalf, kArenaHalf});
    const po::Vec2 bottomRight = toScreen(po::Vec2{kArenaHalf, -kArenaHalf});
    const SDL_FRect arena{topLeft.x, topLeft.y, bottomRight.x - topLeft.x, bottomRight.y - topLeft.y};
    SDL_SetRenderDrawColor(r, 0x4a, 0x55, 0x6b, 0xff);
    SDL_RenderRect(r, &arena);

    constexpr po::f32 kDot = 6.0f;
    rects.clear();
    world.query<Pos>(po::ecs::Without<PlayerInput>{}).each([&](po::ecs::Entity, Pos& p) {
        const po::Vec2 s = toScreen(p.value);
        rects.push_back(SDL_FRect{s.x - kDot * 0.5f, s.y - kDot * 0.5f, kDot, kDot});
    });
    SDL_SetRenderDrawColor(r, 0xff, 0x9f, 0x43, 0xff);
    SDL_RenderFillRects(r, rects.data(), static_cast<int>(rects.size()));

    // Player colours follow the prototype: orange, blue, green, pink.
    constexpr std::array<SDL_FColor, kPlayers> kPlayerColors{{{1.0f, 0.55f, 0.26f, 1.0f},
                                                              {0.24f, 0.72f, 1.0f, 1.0f},
                                                              {0.36f, 0.86f, 0.45f, 1.0f},
                                                              {1.0f, 0.45f, 0.75f, 1.0f}}};
    world.query<Pos, PlayerInput>().each([&](po::ecs::Entity, Pos& p, PlayerInput& pl) {
        const po::Vec2 s = toScreen(p.value);
        const SDL_FColor c = kPlayerColors[pl.player % kPlayers];
        const po::u8 buttons = pl.now.buttons;
        const po::f32 radius = (buttons & po::kButtonJump) != 0 ? 16.0f : 12.0f;
        po::game::fillCircle(r, s, radius, c);
        // One small marker per held action button, in a row above the player.
        for (int i = 0; i < po::kActionButtonCount; ++i) {
            if ((buttons & po::actionButton(i)) != 0) {
                const SDL_FRect mark{s.x - 15.0f + 8.0f * static_cast<po::f32>(i), s.y - radius - 10.0f, 6.0f,
                                     6.0f};
                SDL_SetRenderDrawColor(r, 0xff, 0xff, 0xff, 0xff);
                SDL_RenderFillRect(r, &mark);
            }
        }
        if ((buttons & po::kButtonPick) != 0) {
            po::game::drawCircle(r, s, radius + 6.0f, SDL_FColor{1.0f, 1.0f, 1.0f, 1.0f});
        }
    });
}

// Saves the current render target as a BMP. Must be called before SDL_RenderPresent.
bool saveScreenshot(SDL_Renderer* r, const char* path) {
    SDL_Surface* surface = SDL_RenderReadPixels(r, nullptr);
    if (surface == nullptr) {
        SDL_Log("SDL_RenderReadPixels failed: %s", SDL_GetError());
        return false;
    }
    const bool ok = SDL_SaveBMP(surface, path);
    if (!ok) {
        SDL_Log("SDL_SaveBMP failed: %s", SDL_GetError());
    }
    SDL_DestroySurface(surface);
    return ok;
}

struct WindowedOptions {
    // Capture frame kScreenshotFrame to this file and exit; also drives scripted input.
    const char* screenshotPath = nullptr;
    // Always draw the touch overlay and let the mouse act as a finger (desktop testing).
    bool touchOverlay = false;
};

// The input World: local players, their device bindings, connected gamepads, fingers and
// the on-screen controls are entities; device and touch systems turn them into one InputFrame
// per player each rendered frame. Separate from the simulation World, which only receives
// the resulting frames, so recordings and replays never depend on devices.
struct InputContext {
    po::ecs::World world;
    po::ecs::Scheduler scheduler;
    po::u64 frame = 0;

    explicit InputContext(const po::input::TouchLayout& layout) {
        po::input::registerInputComponents(world);
        po::input::spawnTouchControls(world, layout);
        po::input::spawnLocalPlayers(world, kPlayers, po::platform::kKeyboardSchemeCount);
        po::platform::addInputSystems(scheduler);
    }
    ~InputContext() { po::platform::closeGamepads(world); }
    InputContext(const InputContext&) = delete;
    InputContext& operator=(const InputContext&) = delete;

    std::array<po::InputFrame, kPlayers> sample() {
        scheduler.tick(world, po::ecs::TickContext{frame++, 0.0f, {}});
        std::array<po::InputFrame, kPlayers> frames{};
        po::input::collectInputFrames(world, frames);
        return frames;
    }
};

void forwardToInput(void* user, const SDL_Event& ev) {
    po::platform::handleInputEvent(static_cast<InputContext*>(user)->world, ev);
}

// Pushes finger events the way a real touch screen would (normalized window coordinates),
// so a screenshot run exercises SDL's coordinate conversion, the touch systems and the overlay.
void pushScriptedTouches(const po::input::TouchLayout& layout) {
    auto push = [](SDL_EventType type, SDL_FingerID id, po::Vec2 pos) {
        SDL_Event ev{};
        ev.type = type;
        ev.tfinger.touchID = 1;
        ev.tfinger.fingerID = id;
        ev.tfinger.x = pos.x / static_cast<po::f32>(kWindowW);
        ev.tfinger.y = pos.y / static_cast<po::f32>(kWindowH);
        ev.tfinger.pressure = 1.0f;
        SDL_PushEvent(&ev);
    };
    const po::Vec2 stickStart{220.0f, 520.0f};
    push(SDL_EVENT_FINGER_DOWN, 1, stickStart);
    push(SDL_EVENT_FINGER_MOTION, 1, stickStart + po::Vec2{60.0f, -40.0f}); // up and to the right
    push(SDL_EVENT_FINGER_DOWN, 2, layout.buttons[0].center);               // hold jump
    push(SDL_EVENT_FINGER_DOWN, 3, layout.buttons[3].center);               // hold action 2
}

// Runs the windowed demo. With a screenshot path, captures frame kScreenshotFrame to that
// file and exits (returns 1 if saving failed).
int runWindowed(const WindowedOptions& opt) {
#ifdef SDL_PLATFORM_IOS
    constexpr bool kTouchDevice = true;
#else
    constexpr bool kTouchDevice = false;
#endif
    if (opt.touchOverlay) {
        SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");
    }
    po::SdlContext sdl;
    if (!sdl.ok()) {
        return 1;
    }
    auto window = po::Window::create(kTitle, kWindowW, kWindowH);
    if (!window) {
        return 1;
    }
    SDL_SetRenderVSync(window->renderer(), 1);

    Demo demo;
    const po::input::TouchLayout layout =
        po::input::TouchLayout::standard(static_cast<po::f32>(kWindowW), static_cast<po::f32>(kWindowH));
    InputContext input(layout);
    std::vector<SDL_FRect> rects;
    rects.reserve(kDemoEntityCount);
    po::FixedStepClock clock(kTickSeconds, kMaxStepsPerFrame);
    po::u64 last = SDL_GetTicksNS();
    po::u64 titleTimer = 0;
    int frame = 0;
    constexpr po::u64 kSecondNs = 1'000'000'000ULL;
    const bool scripted = opt.screenshotPath != nullptr;
    if (scripted) {
        pushScriptedTouches(layout);
    }

    while (window->pumpEvents(&forwardToInput, &input)) {
        const po::u64 now = SDL_GetTicksNS();
        const po::u64 frameNs = now - last;
        last = now;

        // Sample once per rendered frame; every tick of this frame sees the same input.
        const auto frames = input.sample();

        // A screenshot run steps exactly one tick per frame so the image is reproducible.
        const int steps =
            scripted ? clock.advance(kTickSeconds) : clock.advance(static_cast<po::f64>(frameNs) * 1e-9);
        for (int s = 0; s < steps; ++s) {
            demo.runTick(clock.tickCount() - static_cast<po::u64>(steps - s), frames);
        }

        titleTimer += frameNs;
        if (titleTimer >= kSecondNs) {
            titleTimer -= kSecondNs;
            const std::string title = std::string(kTitle) + " - tick " + std::to_string(clock.tickCount());
            SDL_SetWindowTitle(window->sdl(), title.c_str());
        }

        renderDemo(window->renderer(), demo.world, rects);
        if (kTouchDevice || opt.touchOverlay || po::input::touchSeen(input.world)) {
            po::game::drawTouchOverlay(window->renderer(), input.world);
        }
        if (scripted && ++frame == kScreenshotFrame) {
            return saveScreenshot(window->renderer(), opt.screenshotPath) ? 0 : 1;
        }
        SDL_RenderPresent(window->renderer());
    }
    return 0;
}

int usage() {
    std::fprintf(stderr, "usage: po_game [--touch | --headless-ticks N | --screenshot FILE.bmp]   (N is a "
                         "positive integer)\n");
    return 2;
}

bool parsePositive(const char* s, po::u64& out) {
    if (s == nullptr || *s < '0' || *s > '9') {
        return false; // also rejects signs and leading whitespace
    }
    char* end = nullptr;
    errno = 0;
    const unsigned long long v = std::strtoull(s, &end, 10);
    if (errno != 0 || *end != '\0' || v == 0) {
        return false;
    }
    out = static_cast<po::u64>(v);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    if (argc == 1) {
        return runWindowed(WindowedOptions{});
    }
    if (argc == 2 && std::strcmp(argv[1], "--touch") == 0) {
        return runWindowed(WindowedOptions{nullptr, true});
    }
    if (argc == 3 && std::strcmp(argv[1], "--screenshot") == 0) {
        return runWindowed(WindowedOptions{argv[2], false});
    }
    if (argc == 3 && std::strcmp(argv[1], "--headless-ticks") == 0) {
        po::u64 ticks = 0;
        if (!parsePositive(argv[2], ticks)) {
            return usage();
        }
        return runHeadless(ticks);
    }
    return usage();
}
