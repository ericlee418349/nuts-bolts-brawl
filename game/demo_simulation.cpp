#include "demo_simulation.hpp"

#include <cstddef>

#include "core/hash.hpp"
#include "core/rng.hpp"
#include "input/player_input.hpp"

namespace prosthetic::game {

namespace {

using input::PlayerInput;

constexpr f32 kPlayerSpeed = 60.0f; // world units per second at full stick deflection

// Explicit Euler integration, pos += vel * dt.
void demoIntegrate(ecs::World& w, const ecs::TickContext& ctx) {
    w.query<Pos, Vel>().each([&](ecs::Entity, Pos& p, const Vel& v) { p.value += v.value * ctx.dt; });
}

// PreSim: moves each player by its PlayerInput component. Holding jump doubles the speed.
// Reads input like any other component; never touches the tick's inputs.
void demoPlayerMove(ecs::World& w, const ecs::TickContext& ctx) {
    w.query<Pos, PlayerInput>().each([&](ecs::Entity, Pos& p, const PlayerInput& in) {
        const f32 speed = kPlayerSpeed * (held(in.now, kButtonJump) ? 2.0f : 1.0f);
        const Vec2 dir{axisToFloat(in.now.moveX), axisToFloat(in.now.moveY)};
        p.value += dir * (speed * ctx.dt);
    });
}

// Keeps every entity inside the arena by wrapping around its edges.
void demoWrap(ecs::World& w, const ecs::TickContext&) {
    w.query<Pos>().each([](ecs::Entity, Pos& p) {
        p.value.x = wrap(p.value.x, -kArenaHalf, kArenaHalf);
        p.value.y = wrap(p.value.y, -kArenaHalf, kArenaHalf);
    });
}

} // namespace

DemoSimulation::DemoSimulation() {
    world.registerComponent<Pos>("Pos");
    world.registerComponent<Vel>("Vel");
    world.registerComponent<PlayerInput>("PlayerInput");
    Pcg32 rng(2026, 12);
    for (int i = 0; i < kDemoEntityCount; ++i) {
        const f32 px = rng.nextFloat01() * 200.0f - 100.0f;
        const f32 py = rng.nextFloat01() * 200.0f - 100.0f;
        const f32 vx = rng.nextFloat01() * 20.0f - 10.0f;
        const f32 vy = rng.nextFloat01() * 20.0f - 10.0f;
        world.spawnWith(Pos{{px, py}}, Vel{{vx, vy}});
    }
    for (u32 i = 0; i < kPlayers; ++i) {
        const f32 x = -45.0f + 30.0f * static_cast<f32>(i);
        world.spawnWith(Pos{{x, 0.0f}}, PlayerInput{static_cast<u8>(i), {}, {}});
    }
    scheduler.add(ecs::Phase::Input, "readPlayerInput", &input::readPlayerInputSystem);
    scheduler.add(ecs::Phase::PreSim, "demoPlayerMove", &demoPlayerMove);
    scheduler.add(ecs::Phase::Physics, "demoIntegrate", &demoIntegrate);
    scheduler.add(ecs::Phase::PostSim, "demoWrap", &demoWrap);
}

void DemoSimulation::runTick(u64 tick, std::span<const InputFrame> inputs) {
    scheduler.tick(world, ecs::TickContext{tick, static_cast<f32>(kTickSeconds), inputs});
}

u64 DemoSimulation::hashPositions() {
    Fnv1a64 h;
    world.query<Pos>().each([&](ecs::Entity, Pos& p) {
        h.value(p.value.x);
        h.value(p.value.y);
    });
    return h.digest();
}

std::array<InputFrame, kPlayers> scriptedInput(u64 tick) {
    constexpr std::array<std::array<i8, 2>, 8> kDirs{
        {{127, 0}, {90, 90}, {0, 127}, {-90, 90}, {-127, 0}, {-90, -90}, {0, -127}, {90, -90}}};
    const auto& d = kDirs[static_cast<std::size_t>((tick / 30) % kDirs.size())];
    std::array<InputFrame, kPlayers> frames{};
    frames[0] = InputFrame{d[0], d[1], (tick / 45) % 2 == 1 ? static_cast<u8>(kButtonJump) : u8{0}, 0};
    return frames;
}

} // namespace prosthetic::game
