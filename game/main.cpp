#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "core/fixed_step_clock.hpp"
#include "core/hash.hpp"
#include "core/rng.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "platform/sdl_context.hpp"
#include "platform/window.hpp"

namespace {

struct Pos {
    po::f32 x, y;
};
struct Vel {
    po::f32 x, y;
};

constexpr po::f64 kTickSeconds = 1.0 / 60.0;
constexpr int kMaxStepsPerFrame = 5;
constexpr int kDemoEntityCount = 256;
constexpr const char* kTitle = "義肢奧運會"; // user-facing string; sources are UTF-8

// Demo system: explicit Euler integration, pos += vel * dt.
void demoIntegrate(po::ecs::World& w, const po::ecs::TickContext& ctx) {
    w.query<Pos, Vel>().each([&](po::ecs::Entity, Pos& p, Vel& v) {
        p.x += v.x * ctx.dt;
        p.y += v.y * ctx.dt;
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
            world.spawnWith(Pos{px, py}, Vel{vx, vy});
        }
        scheduler.add(po::ecs::Phase::Physics, "demoIntegrate", &demoIntegrate);
    }

    void runTick(po::u64 tick) {
        scheduler.tick(world, po::ecs::TickContext{tick, static_cast<po::f32>(kTickSeconds)});
    }

    // Hashes every Pos in query iteration order.
    po::u64 hashPositions() {
        po::Fnv1a64 h;
        world.query<Pos>().each([&](po::ecs::Entity, Pos& p) {
            h.value(p.x);
            h.value(p.y);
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

int runWindowed() {
    po::SdlContext sdl;
    if (!sdl.ok()) {
        return 1;
    }
    auto window = po::Window::create(kTitle, 1280, 720);
    if (!window) {
        return 1;
    }
    SDL_SetRenderVSync(window->renderer(), 1);

    Demo demo;
    po::FixedStepClock clock(kTickSeconds, kMaxStepsPerFrame);
    po::u64 last = SDL_GetTicksNS();
    po::u64 titleTimer = 0;
    constexpr po::u64 kSecondNs = 1'000'000'000ULL;

    while (window->pumpEvents()) {
        const po::u64 now = SDL_GetTicksNS();
        const po::u64 frameNs = now - last;
        last = now;

        const int steps = clock.advance(static_cast<po::f64>(frameNs) * 1e-9);
        for (int s = 0; s < steps; ++s) {
            demo.runTick(clock.tickCount() - static_cast<po::u64>(steps - s));
        }

        titleTimer += frameNs;
        if (titleTimer >= kSecondNs) {
            titleTimer -= kSecondNs;
            const std::string title = std::string(kTitle) + " - tick " + std::to_string(clock.tickCount());
            SDL_SetWindowTitle(window->sdl(), title.c_str());
        }

        SDL_SetRenderDrawColor(window->renderer(), 0x1b, 0x1f, 0x2a, 0xff);
        SDL_RenderClear(window->renderer());
        SDL_RenderPresent(window->renderer());
    }
    return 0;
}

int usage() {
    std::fprintf(stderr, "usage: po_game [--headless-ticks N]   (N is a positive integer)\n");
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
        return runWindowed();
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
