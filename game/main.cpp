#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "core/fixed_step_clock.hpp"
#include "core/hash.hpp"
#include "core/math.hpp"
#include "core/rng.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "platform/sdl_context.hpp"
#include "platform/window.hpp"

namespace {

struct Pos {
    po::Vec2 value;
};
struct Vel {
    po::Vec2 value;
};

constexpr po::f64 kTickSeconds = 1.0 / 60.0;
constexpr int kMaxStepsPerFrame = 5;
constexpr int kDemoEntityCount = 256;
// Entities live in the square [-kArenaHalf, kArenaHalf)^2 and wrap around its edges.
constexpr po::f32 kArenaHalf = 100.0f;
constexpr int kWindowW = 1280;
constexpr int kWindowH = 720;
constexpr int kScreenshotFrame = 120;        // frame captured by --screenshot (2 s at 60 Hz)
constexpr const char* kTitle = "義肢奧運會"; // user-facing string; sources are UTF-8

// Demo system: explicit Euler integration, pos += vel * dt.
void demoIntegrate(po::ecs::World& w, const po::ecs::TickContext& ctx) {
    w.query<Pos, Vel>().each([&](po::ecs::Entity, Pos& p, const Vel& v) { p.value += v.value * ctx.dt; });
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
// velocities uniform in [-10, 10) (world units and units per second).
struct Demo {
    po::ecs::World world;
    po::ecs::Scheduler scheduler;

    Demo() {
        world.registerComponent<Pos>("Pos");
        world.registerComponent<Vel>("Vel");
        po::Pcg32 rng(2026, 12);
        for (int i = 0; i < kDemoEntityCount; ++i) {
            const po::f32 px = rng.nextFloat01() * 200.0f - 100.0f;
            const po::f32 py = rng.nextFloat01() * 200.0f - 100.0f;
            const po::f32 vx = rng.nextFloat01() * 20.0f - 10.0f;
            const po::f32 vy = rng.nextFloat01() * 20.0f - 10.0f;
            world.spawnWith(Pos{{px, py}}, Vel{{vx, vy}});
        }
        scheduler.add(po::ecs::Phase::Physics, "demoIntegrate", &demoIntegrate);
        scheduler.add(po::ecs::Phase::PostSim, "demoWrap", &demoWrap);
    }

    void runTick(po::u64 tick) {
        scheduler.tick(world, po::ecs::TickContext{tick, static_cast<po::f32>(kTickSeconds)});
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

int runHeadless(po::u64 ticks) {
    Demo demo;
    po::FixedStepClock clock(kTickSeconds, kMaxStepsPerFrame);
    po::u64 digest = 0;
    for (po::u64 i = 0; i < ticks; ++i) {
        // Feed exactly one tick of time per frame so every frame runs one step.
        const int steps = clock.advance(kTickSeconds);
        for (int s = 0; s < steps; ++s) {
            demo.runTick(clock.tickCount() - 1);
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

// Draws every entity as a small square. The rect buffer is reserved once by the caller, so
// steady-state frames do not allocate.
void renderDemo(SDL_Renderer* r, po::ecs::World& world, std::vector<SDL_FRect>& rects) {
    constexpr po::f32 kScale = (kWindowH * 0.9f) / (2.0f * kArenaHalf); // pixels per world unit
    constexpr po::f32 kSize = 6.0f;
    const po::f32 cx = kWindowW * 0.5f;
    const po::f32 cy = kWindowH * 0.5f;

    SDL_SetRenderDrawColor(r, 0x1b, 0x1f, 0x2a, 0xff);
    SDL_RenderClear(r);

    // Arena outline.
    const po::f32 half = kArenaHalf * kScale;
    const SDL_FRect arena{cx - half, cy - half, 2.0f * half, 2.0f * half};
    SDL_SetRenderDrawColor(r, 0x4a, 0x55, 0x6b, 0xff);
    SDL_RenderRect(r, &arena);

    rects.clear();
    world.query<Pos>().each([&](po::ecs::Entity, Pos& p) {
        // World +y is up, screen +y is down.
        rects.push_back(SDL_FRect{cx + p.value.x * kScale - kSize * 0.5f,
                                  cy - p.value.y * kScale - kSize * 0.5f, kSize, kSize});
    });
    SDL_SetRenderDrawColor(r, 0xff, 0x9f, 0x43, 0xff);
    SDL_RenderFillRects(r, rects.data(), static_cast<int>(rects.size()));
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

// Runs the windowed demo. With screenshotPath set, captures frame kScreenshotFrame to that
// file and exits (returns 1 if saving failed).
int runWindowed(const char* screenshotPath) {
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
    std::vector<SDL_FRect> rects;
    rects.reserve(kDemoEntityCount);
    po::FixedStepClock clock(kTickSeconds, kMaxStepsPerFrame);
    po::u64 last = SDL_GetTicksNS();
    po::u64 titleTimer = 0;
    int frame = 0;
    constexpr po::u64 kSecondNs = 1'000'000'000ULL;

    while (window->pumpEvents()) {
        const po::u64 now = SDL_GetTicksNS();
        const po::u64 frameNs = now - last;
        last = now;

        // A screenshot run steps exactly one tick per frame so the image is reproducible.
        const int steps = screenshotPath != nullptr ? clock.advance(kTickSeconds)
                                                    : clock.advance(static_cast<po::f64>(frameNs) * 1e-9);
        for (int s = 0; s < steps; ++s) {
            demo.runTick(clock.tickCount() - static_cast<po::u64>(steps - s));
        }

        titleTimer += frameNs;
        if (titleTimer >= kSecondNs) {
            titleTimer -= kSecondNs;
            const std::string title = std::string(kTitle) + " - tick " + std::to_string(clock.tickCount());
            SDL_SetWindowTitle(window->sdl(), title.c_str());
        }

        renderDemo(window->renderer(), demo.world, rects);
        if (screenshotPath != nullptr && ++frame == kScreenshotFrame) {
            return saveScreenshot(window->renderer(), screenshotPath) ? 0 : 1;
        }
        SDL_RenderPresent(window->renderer());
    }
    return 0;
}

int usage() {
    std::fprintf(stderr,
                 "usage: po_game [--headless-ticks N | --screenshot FILE.bmp]   (N is a positive integer)\n");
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
        return runWindowed(nullptr);
    }
    if (argc == 3 && std::strcmp(argv[1], "--screenshot") == 0) {
        return runWindowed(argv[2]);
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
