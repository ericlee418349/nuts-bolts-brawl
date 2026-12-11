#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <array>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <span>
#include <string>
#include <vector>

#include "bench/bench.hpp"
#include "core/fixed_step_clock.hpp"
#include "core/input_frame.hpp"
#include "core/math.hpp"
#include "core/types.hpp"
#include "draw.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "game_assets.hpp"
#include "input/input_components.hpp"
#include "input/touch_systems.hpp"
#include "platform/input_devices.hpp"
#include "platform/sdl_context.hpp"
#include "platform/window.hpp"
#include "sandbox/sandbox_level.hpp"
#include "view/arena_view.hpp"
#include "view/bench_overlay.hpp"

namespace {

constexpr prosthetic::u32 kPlayers = prosthetic::input::kMaxLocalPlayers;
constexpr prosthetic::f64 kTickSeconds = 1.0 / 60.0; // tuning physics.tickHz
constexpr prosthetic::f32 kPixelsPerUnit = 34.0f;

constexpr int kMaxStepsPerFrame = 5;
constexpr int kWindowW = 1280;
constexpr int kWindowH = 720;
constexpr int kScreenshotFrame = 120;        // frame captured by --screenshot (2 s at 60 Hz)
constexpr int kRecordFrames = 480;           // frames saved by --record (8 s at 60 Hz)
constexpr const char* kTitle = "義肢奧運會"; // user-facing string; sources are UTF-8

// Runs the test-drive sandbox with every player's starter rig and a fixed input script on the
// built-in tuning, and prints the final state hash. Two runs must print the same line.
int runHeadless(prosthetic::u64 ticks) {
    const prosthetic::u64 digest = prosthetic::game::runScriptedSandbox(ticks, kPlayers);
    std::printf("ticks=%llu hash=%016llx\n", static_cast<unsigned long long>(ticks),
                static_cast<unsigned long long>(digest));
    return 0;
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
    // Save kRecordFrames frames as DIR/frame_NNNN.bmp and exit, driven by animated touches.
    const char* recordDir = nullptr;
    // Read data files from this directory instead of the default (see findAssetDirectory).
    const char* assetDir = nullptr;
};

// The input World: local players, their device bindings, connected gamepads, fingers and
// the on-screen controls are entities; device and touch systems turn them into one InputFrame
// per player each rendered frame. Separate from the simulation World, which only receives
// the resulting frames, so recordings and replays never depend on devices.
struct InputContext {
    prosthetic::ecs::World world;
    prosthetic::ecs::Scheduler scheduler;
    prosthetic::u64 frame = 0;

    explicit InputContext(const prosthetic::input::TouchLayout& layout) {
        prosthetic::input::registerInputComponents(world);
        prosthetic::input::spawnTouchControls(world, layout);
        prosthetic::input::spawnLocalPlayers(world, kPlayers, prosthetic::platform::kKeyboardSchemeCount);
        prosthetic::platform::addInputSystems(scheduler);
    }
    ~InputContext() { prosthetic::platform::closeGamepads(world); }
    InputContext(const InputContext&) = delete;
    InputContext& operator=(const InputContext&) = delete;

    std::array<prosthetic::InputFrame, kPlayers> sample() {
        scheduler.tick(world, prosthetic::ecs::TickContext{frame++, 0.0f, {}});
        std::array<prosthetic::InputFrame, kPlayers> frames{};
        prosthetic::input::collectInputFrames(world, frames);
        return frames;
    }
};

void forwardToInput(void* user, const SDL_Event& ev) {
    prosthetic::platform::handleInputEvent(static_cast<InputContext*>(user)->world, ev);
}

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

// Animated touches for --record: the stick finger circles, jump is held in two bursts, pick is
// held once, and the four action buttons are tapped in turn. A pure function of the frame.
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

// Pane of player p in the 2x2 split screen.
SDL_FRect paneOf(prosthetic::u32 p) {
    const prosthetic::f32 w = static_cast<prosthetic::f32>(kWindowW) * 0.5f;
    const prosthetic::f32 h = static_cast<prosthetic::f32>(kWindowH) * 0.5f;
    return SDL_FRect{static_cast<prosthetic::f32>(p % 2) * w, static_cast<prosthetic::f32>(p / 2) * h, w, h};
}

// The build bench and one arena view per player. Rebuilt when tuning.json changes; designs
// and modes carry over.
struct BenchScreen {
    std::unique_ptr<prosthetic::game::BuildBench> bench;
    std::array<std::unique_ptr<prosthetic::game::ArenaView>, kPlayers> views;
    prosthetic::u64 tuningHash = 0;

    void open(SDL_Renderer* r, const prosthetic::game::Tuning& tuning) {
        using namespace prosthetic::game;
        std::array<BenchPlayer, kPlayers> kept{};
        const bool reopen = bench != nullptr;
        for (prosthetic::u32 p = 0; reopen && p < kPlayers; ++p) {
            kept[p] = *bench->world.get<BenchPlayer>(bench->playerEntity(p));
        }
        bench = std::make_unique<BuildBench>(tuning, kPlayers);
        tuningHash = hashTuning(tuning);
        for (prosthetic::u32 p = 0; p < kPlayers; ++p) {
            if (reopen) {
                bench->setDesign(p, kept[p].design, kept[p].mode);
            }
            Arena& arena = *bench->world.get<BenchSandbox>(bench->playerEntity(p))->arena;
            if (views[p] == nullptr) {
                views[p] = std::make_unique<ArenaView>(r, arena, paneOf(p), kPixelsPerUnit);
            } else {
                views[p]->setArena(arena);
            }
        }
    }

    void render(SDL_Renderer* r, prosthetic::f32 alpha, const prosthetic::game::Theme& theme) {
        using namespace prosthetic::game;
        for (prosthetic::u32 p = 0; p < kPlayers; ++p) {
            views[p]->follow(bench->world.get<BenchSandbox>(bench->playerEntity(p))->rig,
                             prosthetic::Vec2{0.0f, 1.5f});
            views[p]->render(alpha, theme);
            drawBenchOverlay(r, *views[p], *bench, p, theme);
        }
        SDL_SetRenderDrawColorFloat(r, 0.0f, 0.0f, 0.0f, 1.0f);
        const prosthetic::f32 w = static_cast<prosthetic::f32>(kWindowW);
        const prosthetic::f32 h = static_cast<prosthetic::f32>(kWindowH);
        const SDL_FRect vertical{w * 0.5f - 1.0f, 0.0f, 2.0f, h};
        const SDL_FRect horizontal{0.0f, h * 0.5f - 1.0f, w, 2.0f};
        SDL_RenderFillRect(r, &vertical);
        SDL_RenderFillRect(r, &horizontal);
    }
};

// Runs the build bench. With a screenshot path, every player gets a starter rig (half of them
// test-drive it on a fixed input script), frame kScreenshotFrame is saved to that file and the program exits
// (returns 1 if saving failed).
int runWindowed(const WindowedOptions& opt) {
#ifdef SDL_PLATFORM_IOS
    constexpr bool kTouchDevice = true;
#else
    constexpr bool kTouchDevice = false;
#endif
    if (opt.touchOverlay) {
        SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "1");
    }
    prosthetic::SdlContext sdl;
    if (!sdl.ok()) {
        return 1;
    }
    auto window = prosthetic::Window::create(kTitle, kWindowW, kWindowH);
    if (!window) {
        return 1;
    }
    SDL_SetRenderVSync(window->renderer(), 1);

    prosthetic::game::GameAssets assets(prosthetic::game::findAssetDirectory(opt.assetDir));
    assets.update(); // read the data files before the bench copies the tuning
    BenchScreen screen;
    screen.open(window->renderer(), assets.currentTuning());
    const prosthetic::input::TouchLayout layout = prosthetic::input::TouchLayout::standard(
        static_cast<prosthetic::f32>(kWindowW), static_cast<prosthetic::f32>(kWindowH));
    InputContext input(layout);
    prosthetic::FixedStepClock clock(kTickSeconds, kMaxStepsPerFrame);
    prosthetic::u64 last = SDL_GetTicksNS();
    prosthetic::u64 titleTimer = 0;
    int frame = 0;
    constexpr prosthetic::u64 kSecondNs = 1'000'000'000ULL;
    const bool recording = opt.recordDir != nullptr;
    const bool scripted = opt.screenshotPath != nullptr || recording;
    if (opt.screenshotPath != nullptr) {
        for (prosthetic::u32 p = 0; p < kPlayers; ++p) {
            // Players 1 and 3 show the build screen, players 2 and 4 test-drive.
            screen.bench->setDesign(p, prosthetic::game::starterBlueprint(p),
                                    p % 2 == 0 ? prosthetic::game::BenchMode::Edit
                                               : prosthetic::game::BenchMode::Drive);
        }
    }

    while (window->pumpEvents(&forwardToInput, &input)) {
        const prosthetic::u64 now = SDL_GetTicksNS();
        const prosthetic::u64 frameNs = now - last;
        last = now;

        if (recording) {
            pushRecordedTouches(layout, frame);
        }
        // Sample once per rendered frame; every tick of this frame sees the same input.
        auto frames = input.sample();
        if (opt.screenshotPath != nullptr) {
            for (prosthetic::u32 p = 0; p < kPlayers; ++p) {
                frames[p] = p % 2 == 0 ? prosthetic::InputFrame{}
                                       : prosthetic::game::scriptedDriveInput(clock.tickCount(), p);
            }
        }

        // A screenshot run steps exactly one tick per frame so the image is reproducible.
        const int steps = scripted ? clock.advance(kTickSeconds)
                                   : clock.advance(static_cast<prosthetic::f64>(frameNs) * 1e-9);
        for (int s = 0; s < steps; ++s) {
            screen.bench->step(frames);
        }

        titleTimer += frameNs;
        if (titleTimer >= kSecondNs) {
            titleTimer -= kSecondNs;
            const std::string title = std::string(kTitle) + " - tick " + std::to_string(clock.tickCount());
            SDL_SetWindowTitle(window->sdl(), title.c_str());
        }

        assets.update(); // picks up edited data files
        if (prosthetic::game::hashTuning(assets.currentTuning()) != screen.tuningHash) {
            screen.open(window->renderer(), assets.currentTuning());
        }
        // Each view World reads its sandbox, interpolates between the last two ticks and draws.
        screen.render(window->renderer(), static_cast<prosthetic::f32>(clock.alpha()), assets.currentTheme());
        if (kTouchDevice || opt.touchOverlay || prosthetic::input::touchSeen(input.world)) {
            prosthetic::game::drawTouchOverlay(window->renderer(), input.world);
        }
        if (recording) {
            char path[512];
            std::snprintf(path, sizeof path, "%s/frame_%04d.bmp", opt.recordDir, frame);
            if (!saveScreenshot(window->renderer(), path)) {
                return 1;
            }
            if (++frame == kRecordFrames) {
                return 0;
            }
        } else if (scripted && ++frame == kScreenshotFrame) {
            return saveScreenshot(window->renderer(), opt.screenshotPath) ? 0 : 1;
        }
        SDL_RenderPresent(window->renderer());
    }
    return 0;
}

int usage() {
    std::fprintf(
        stderr, "usage: prosthetic_olympics [--assets DIR] [--touch | --screenshot FILE.bmp | --record DIR]\n"
                "       prosthetic_olympics --headless-ticks N   (N is a positive integer)\n");
    return 2;
}

bool parsePositive(const char* s, prosthetic::u64& out) {
    if (s == nullptr || *s < '0' || *s > '9') {
        return false; // also rejects signs and leading whitespace
    }
    char* end = nullptr;
    errno = 0;
    const unsigned long long v = std::strtoull(s, &end, 10);
    if (errno != 0 || *end != '\0' || v == 0) {
        return false;
    }
    out = static_cast<prosthetic::u64>(v);
    return true;
}

} // namespace

int main(int argc, char** argv) {
    WindowedOptions opt;
    int i = 1;
    // --assets DIR may precede any windowed mode.
    if (argc >= 3 && std::strcmp(argv[1], "--assets") == 0) {
        opt.assetDir = argv[2];
        i = 3;
    }
    const int rest = argc - i;
    if (rest == 0) {
        return runWindowed(opt);
    }
    if (rest == 1 && std::strcmp(argv[i], "--touch") == 0) {
        opt.touchOverlay = true;
        return runWindowed(opt);
    }
    if (rest == 2 && std::strcmp(argv[i], "--record") == 0) {
        opt.recordDir = argv[i + 1];
        return runWindowed(opt);
    }
    if (rest == 2 && std::strcmp(argv[i], "--screenshot") == 0) {
        opt.screenshotPath = argv[i + 1];
        return runWindowed(opt);
    }
    // The headless run never reads data files: it must hash the same on every machine.
    if (rest == 2 && i == 1 && std::strcmp(argv[i], "--headless-ticks") == 0) {
        prosthetic::u64 ticks = 0;
        if (!parsePositive(argv[i + 1], ticks)) {
            return usage();
        }
        return runHeadless(ticks);
    }
    return usage();
}
