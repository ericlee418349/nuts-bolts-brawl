#include <catch2/catch_test_macros.hpp>

#include <array>

#include "alloc_counter.hpp"
#include "core/input_frame.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "input/input_components.hpp"
#include "input/player_input.hpp"
#include "input/touch_systems.hpp"

using nuts_bolts::InputFrame;
using nuts_bolts::Vec2;
using nuts_bolts::ecs::Entity;
using nuts_bolts::ecs::Phase;
using nuts_bolts::ecs::Scheduler;
using nuts_bolts::ecs::TickContext;
using nuts_bolts::ecs::World;
using namespace nuts_bolts::input;

namespace {

// An input World with the standard layout, `players` local players and only the
// platform-independent systems (no keyboard or gamepad).
struct TouchFixture {
    World w;
    Scheduler s;
    TouchLayout layout = TouchLayout::standard(1280.0f, 720.0f);
    nuts_bolts::u64 frame = 0;

    explicit TouchFixture(nuts_bolts::u32 players = 1) {
        registerInputComponents(w);
        spawnTouchControls(w, layout);
        spawnLocalPlayers(w, players, 0);
        s.add(Phase::Input, "clear", &clearPlayerInputSystem);
        s.add(Phase::Input, "stick", &touchStickSystem);
        s.add(Phase::Input, "buttons", &touchButtonSystem);
        s.add(Phase::Input, "toPlayers", &touchToPlayersSystem);
    }

    InputFrame run() {
        s.tick(w, TickContext{frame++, 0.0f, {}});
        return touchFrame(w);
    }

    TouchStick stick() {
        TouchStick out{};
        w.query<TouchStick>().each([&](Entity, TouchStick& st) { out = st; });
        return out;
    }

    nuts_bolts::u32 fingers() { return w.query<Finger>().count(); }

    std::array<InputFrame, kMaxLocalPlayers> players() {
        std::array<InputFrame, kMaxLocalPlayers> out{};
        collectInputFrames(w, out);
        return out;
    }
};

} // namespace

TEST_CASE("standard layout keeps every button on screen and off the stick zone", "[input][touch]") {
    const TouchLayout l = TouchLayout::standard(1280.0f, 720.0f);
    for (const TouchButtonDesc& b : l.buttons) {
        REQUIRE(b.center.x - b.radius >= l.stickZoneRight);
        REQUIRE(b.center.x + b.radius <= l.width);
        REQUIRE(b.center.y - b.radius >= 0.0f);
        REQUIRE(b.center.y + b.radius <= l.height);
    }
    // Hit areas must not overlap, or one thumb would press two buttons.
    for (std::size_t i = 0; i < l.buttons.size(); ++i) {
        for (std::size_t j = i + 1; j < l.buttons.size(); ++j) {
            const nuts_bolts::f32 reach = (l.buttons[i].radius + l.buttons[j].radius) * l.hitScale;
            REQUIRE(nuts_bolts::lengthSq(l.buttons[i].center - l.buttons[j].center) > reach * reach);
        }
    }
}

TEST_CASE("layout scales with screen height", "[input][touch]") {
    const TouchLayout small = TouchLayout::standard(1280.0f, 720.0f);
    const TouchLayout big = TouchLayout::standard(2560.0f, 1440.0f);
    REQUIRE(big.stickRadius == small.stickRadius * 2.0f);
    REQUIRE(big.buttons[0].radius == small.buttons[0].radius * 2.0f);
    REQUIRE(big.buttons[0].center == small.buttons[0].center * 2.0f);
}

TEST_CASE("touch controls are entities", "[input][touch][ecs]") {
    TouchFixture f;
    REQUIRE(f.w.query<TouchStick>().count() == 1);
    REQUIRE(f.w.query<TouchButton>().count() == kTouchButtonCount);
    REQUIRE(f.w.query<LocalPlayer, PlayerInputState, TouchBinding>().count() == 1);
    REQUIRE(f.run() == InputFrame{});
    REQUIRE_FALSE(f.stick().active);
    REQUIRE_FALSE(touchSeen(f.w));
}

TEST_CASE("each finger is an entity for as long as it touches the screen", "[input][touch][ecs]") {
    TouchFixture f;
    touchFingerDown(f.w, 7, Vec2{700.0f, 100.0f});
    touchFingerDown(f.w, 8, Vec2{800.0f, 100.0f});
    REQUIRE(f.fingers() == 2);
    touchFingerDown(f.w, 7, Vec2{710.0f, 100.0f}); // repeated down is a move
    REQUIRE(f.fingers() == 2);
    touchFingerUp(f.w, 7);
    touchFingerUp(f.w, 42); // unknown ids are ignored
    touchFingerMove(f.w, 42, Vec2{});
    REQUIRE(f.fingers() == 1);

    for (nuts_bolts::u64 id = 100; id < 120; ++id) {
        touchFingerDown(f.w, id, Vec2{700.0f, 100.0f});
    }
    REQUIRE(f.fingers() == kMaxFingers);
    touchClearFingers(f.w);
    REQUIRE(f.fingers() == 0);
}

TEST_CASE("a finger on the left becomes a floating stick", "[input][touch]") {
    TouchFixture f;
    const nuts_bolts::f32 r = f.layout.stickRadius;
    const Vec2 base{200.0f, 500.0f};
    touchFingerDown(f.w, 7, base);
    REQUIRE(f.run() == InputFrame{}); // no deflection yet
    REQUIRE(f.stick().active);
    REQUIRE(f.stick().base == base);
    REQUIRE(touchSeen(f.w));

    touchFingerMove(f.w, 7, base + Vec2{r, 0.0f});
    REQUIRE(f.run().moveX == 127);

    touchFingerMove(f.w, 7, base + Vec2{0.0f, -r * 0.5f}); // screen up
    const InputFrame up = f.run();
    REQUIRE(up.moveX == 0);
    REQUIRE(up.moveY == 64);

    touchFingerMove(f.w, 7, base + Vec2{-3.0f * r, 0.0f}); // beyond the radius clamps
    REQUIRE(f.run().moveX == -127);
    REQUIRE(f.stick().knob == base + Vec2{-r, 0.0f});

    touchFingerUp(f.w, 7);
    REQUIRE(f.run() == InputFrame{});
    REQUIRE_FALSE(f.stick().active);
}

TEST_CASE("the stick base is where the finger landed, even if it moved before the systems ran",
          "[input][touch]") {
    TouchFixture f;
    touchFingerDown(f.w, 1, Vec2{200.0f, 500.0f});
    touchFingerMove(f.w, 1, Vec2{200.0f + f.layout.stickRadius, 500.0f});
    REQUIRE(f.run().moveX == 127);
    REQUIRE(f.stick().base == Vec2{200.0f, 500.0f});
}

TEST_CASE("small stick movements fall in the dead zone", "[input][touch]") {
    TouchFixture f;
    touchFingerDown(f.w, 1, Vec2{200.0f, 500.0f});
    touchFingerMove(f.w, 1, Vec2{200.0f + f.layout.stickRadius * 0.1f, 500.0f});
    REQUIRE(f.run().moveX == 0);
}

TEST_CASE("buttons are held while a finger is on them", "[input][touch]") {
    TouchFixture f;
    const auto& b = f.layout.buttons;
    touchFingerDown(f.w, 1, b[0].center);
    touchFingerDown(f.w, 2, b[3].center + Vec2{b[3].radius * 1.1f, 0.0f}); // just outside, within hitScale
    REQUIRE(f.run().buttons == (nuts_bolts::kButtonJump | nuts_bolts::kButtonAction2));

    // Sliding off a button releases it; sliding onto another presses that one.
    touchFingerMove(f.w, 1, b[1].center);
    REQUIRE(f.run().buttons == (nuts_bolts::kButtonPick | nuts_bolts::kButtonAction2));
    touchFingerUp(f.w, 2);
    REQUIRE(f.run().buttons == nuts_bolts::kButtonPick);
}

TEST_CASE("stick and buttons work together, and the stick finger never presses buttons", "[input][touch]") {
    TouchFixture f;
    const auto& b = f.layout.buttons;
    touchFingerDown(f.w, 1, Vec2{150.0f, 550.0f});
    touchFingerDown(f.w, 2, b[0].center);
    REQUIRE(f.run().buttons == nuts_bolts::kButtonJump);

    touchFingerMove(f.w, 1, b[2].center); // the stick finger drags across a button
    const InputFrame frame = f.run();
    REQUIRE(frame.buttons == nuts_bolts::kButtonJump);
    REQUIRE(frame.moveX == 127);
}

TEST_CASE("a second finger in the stick zone does not steal the stick", "[input][touch]") {
    TouchFixture f;
    touchFingerDown(f.w, 1, Vec2{100.0f, 500.0f});
    touchFingerDown(f.w, 2, Vec2{300.0f, 300.0f});
    (void)f.run();
    REQUIRE(f.stick().base == Vec2{100.0f, 500.0f});
    touchFingerUp(f.w, 1);
    (void)f.run();
    REQUIRE_FALSE(f.stick().active); // finger 2 stays a plain finger
    touchFingerDown(f.w, 3, Vec2{120.0f, 520.0f});
    (void)f.run();
    REQUIRE(f.stick().base == Vec2{120.0f, 520.0f});
}

TEST_CASE("only players with a TouchBinding receive touch input", "[input][touch][ecs]") {
    TouchFixture f(3);
    touchFingerDown(f.w, 1, f.layout.buttons[0].center);
    (void)f.run();
    auto frames = f.players();
    REQUIRE(frames[0].buttons == nuts_bolts::kButtonJump);
    REQUIRE(frames[1] == InputFrame{});
    REQUIRE(frames[2] == InputFrame{});

    // Rebinding is just moving the component.
    Entity p0{};
    Entity p2{};
    f.w.query<LocalPlayer>().each([&](Entity e, LocalPlayer& p) {
        if (p.index == 0) p0 = e;
        if (p.index == 2) p2 = e;
    });
    f.w.remove<TouchBinding>(p0);
    f.w.add<TouchBinding>(p2);
    (void)f.run();
    frames = f.players();
    REQUIRE(frames[0] == InputFrame{});
    REQUIRE(frames[2].buttons == nuts_bolts::kButtonJump);
}

TEST_CASE("readPlayerInputSystem copies each tick's input into PlayerInput", "[input][ecs]") {
    World w;
    w.registerComponent<PlayerInput>("PlayerInput");
    const Entity a = w.spawnWith(PlayerInput{0, {}, {}});
    const Entity b = w.spawnWith(PlayerInput{3, {}, {}}); // no input for player 3 this tick

    const std::array<InputFrame, 2> tick1{InputFrame{10, 0, nuts_bolts::kButtonJump, 0}, InputFrame{}};
    readPlayerInputSystem(w, TickContext{0, 0.1f, tick1});
    REQUIRE(w.get<PlayerInput>(a)->now == tick1[0]);
    REQUIRE(w.get<PlayerInput>(b)->now == InputFrame{});

    const std::array<InputFrame, 1> tick2{InputFrame{0, 0, 0, 0}};
    readPlayerInputSystem(w, TickContext{1, 0.1f, tick2});
    const PlayerInput& in = *w.get<PlayerInput>(a);
    REQUIRE(in.prev == tick1[0]);
    REQUIRE(in.now == InputFrame{});
    REQUIRE_FALSE(nuts_bolts::pressed(in.now, in.prev, nuts_bolts::kButtonJump));
}

TEST_CASE("touch input never allocates once warmed up", "[input][touch][ecs]") {
    TouchFixture f;
    auto step = [&](nuts_bolts::u64 i) {
        touchFingerDown(f.w, i % 12, Vec2{static_cast<nuts_bolts::f32>(i % 1280), 500.0f});
        touchFingerMove(f.w, i % 12, Vec2{static_cast<nuts_bolts::f32>((i * 7) % 1280), 400.0f});
        (void)f.run();
        if (i % 3 == 0) touchFingerUp(f.w, (i + 5) % 12);
        if (i % 97 == 0) touchClearFingers(f.w);
    };
    for (nuts_bolts::u64 i = 0; i < 200; ++i) {
        step(i); // warm-up: the Finger archetype, its chunk and every query cache entry exist
    }
    nuts_bolts::test::AllocScope scope;
    for (nuts_bolts::u64 i = 200; i < 1200; ++i) {
        step(i);
    }
    REQUIRE(scope.count() == 0);
}
