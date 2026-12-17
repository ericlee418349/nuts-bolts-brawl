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
    TouchLayout layout = TouchLayout::Standard(1280.0f, 720.0f);
    nuts_bolts::u64 frame = 0;

    explicit TouchFixture(nuts_bolts::u32 playerCount = 1) {
        RegisterInputComponents(w);
        SpawnTouchControls(w, layout);
        SpawnLocalPlayers(w, playerCount, 0);
        s.Add(Phase::Input, "clear", &ClearPlayerInputSystem);
        s.Add(Phase::Input, "stick", &UpdateTouchStickSystem);
        s.Add(Phase::Input, "buttons", &UpdateTouchButtonSystem);
        s.Add(Phase::Input, "toPlayers", &MergeTouchInputSystem);
    }

    InputFrame RunTick() {
        s.Tick(w, TickContext{frame++, 0.0f, {}});
        return GetTouchInputFrame(w);
    }

    TouchStick GetStick() {
        TouchStick out{};
        w.Query<TouchStick>().Each([&](Entity, TouchStick& st) { out = st; });
        return out;
    }

    nuts_bolts::u32 CountFingers() { return w.Query<Finger>().Count(); }

    std::array<InputFrame, MAX_LOCAL_PLAYERS> RunPlayers() {
        std::array<InputFrame, MAX_LOCAL_PLAYERS> out{};
        CollectInputFrames(w, out);
        return out;
    }
};

} // namespace

TEST_CASE("standard layout keeps every button on screen and off the stick zone", "[input][touch]") {
    const TouchLayout l = TouchLayout::Standard(1280.0f, 720.0f);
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
            REQUIRE(nuts_bolts::LengthSq(l.buttons[i].center - l.buttons[j].center) > reach * reach);
        }
    }
}

TEST_CASE("layout scales with screen height", "[input][touch]") {
    const TouchLayout small = TouchLayout::Standard(1280.0f, 720.0f);
    const TouchLayout big = TouchLayout::Standard(2560.0f, 1440.0f);
    REQUIRE(big.stickRadius == small.stickRadius * 2.0f);
    REQUIRE(big.buttons[0].radius == small.buttons[0].radius * 2.0f);
    REQUIRE(big.buttons[0].center == small.buttons[0].center * 2.0f);
}

TEST_CASE("touch controls are entities", "[input][touch][ecs]") {
    TouchFixture f;
    REQUIRE(f.w.Query<TouchStick>().Count() == 1);
    REQUIRE(f.w.Query<TouchButton>().Count() == TOUCH_BUTTON_COUNT);
    REQUIRE(f.w.Query<LocalPlayer, PlayerInputState, TouchBinding>().Count() == 1);
    REQUIRE(f.RunTick() == InputFrame{});
    REQUIRE_FALSE(f.GetStick().isActive);
    REQUIRE_FALSE(HasSeenTouch(f.w));
}

TEST_CASE("each finger is an entity for as long as it touches the screen", "[input][touch][ecs]") {
    TouchFixture f;
    HandleFingerDown(f.w, 7, Vec2{700.0f, 100.0f});
    HandleFingerDown(f.w, 8, Vec2{800.0f, 100.0f});
    REQUIRE(f.CountFingers() == 2);
    HandleFingerDown(f.w, 7, Vec2{710.0f, 100.0f}); // repeated down is a move
    REQUIRE(f.CountFingers() == 2);
    HandleFingerUp(f.w, 7);
    HandleFingerUp(f.w, 42); // unknown ids are ignored
    HandleFingerMove(f.w, 42, Vec2{});
    REQUIRE(f.CountFingers() == 1);

    for (nuts_bolts::u64 id = 100; id < 120; ++id) {
        HandleFingerDown(f.w, id, Vec2{700.0f, 100.0f});
    }
    REQUIRE(f.CountFingers() == MAX_FINGERS);
    ClearTouchFingers(f.w);
    REQUIRE(f.CountFingers() == 0);
}

TEST_CASE("a finger on the left becomes a floating stick", "[input][touch]") {
    TouchFixture f;
    const nuts_bolts::f32 r = f.layout.stickRadius;
    const Vec2 base{200.0f, 500.0f};
    HandleFingerDown(f.w, 7, base);
    REQUIRE(f.RunTick() == InputFrame{}); // no deflection yet
    REQUIRE(f.GetStick().isActive);
    REQUIRE(f.GetStick().base == base);
    REQUIRE(HasSeenTouch(f.w));

    HandleFingerMove(f.w, 7, base + Vec2{r, 0.0f});
    REQUIRE(f.RunTick().moveX == 127);

    HandleFingerMove(f.w, 7, base + Vec2{0.0f, -r * 0.5f}); // screen up
    const InputFrame up = f.RunTick();
    REQUIRE(up.moveX == 0);
    REQUIRE(up.moveY == 64);

    HandleFingerMove(f.w, 7, base + Vec2{-3.0f * r, 0.0f}); // beyond the radius clamps
    REQUIRE(f.RunTick().moveX == -127);
    REQUIRE(f.GetStick().knob == base + Vec2{-r, 0.0f});

    HandleFingerUp(f.w, 7);
    REQUIRE(f.RunTick() == InputFrame{});
    REQUIRE_FALSE(f.GetStick().isActive);
}

TEST_CASE("the stick base is where the finger landed, even if it moved before the systems ran",
          "[input][touch]") {
    TouchFixture f;
    HandleFingerDown(f.w, 1, Vec2{200.0f, 500.0f});
    HandleFingerMove(f.w, 1, Vec2{200.0f + f.layout.stickRadius, 500.0f});
    REQUIRE(f.RunTick().moveX == 127);
    REQUIRE(f.GetStick().base == Vec2{200.0f, 500.0f});
}

TEST_CASE("small stick movements fall in the dead zone", "[input][touch]") {
    TouchFixture f;
    HandleFingerDown(f.w, 1, Vec2{200.0f, 500.0f});
    HandleFingerMove(f.w, 1, Vec2{200.0f + f.layout.stickRadius * 0.1f, 500.0f});
    REQUIRE(f.RunTick().moveX == 0);
}

TEST_CASE("buttons are held while a finger is on them", "[input][touch]") {
    TouchFixture f;
    const auto& b = f.layout.buttons;
    HandleFingerDown(f.w, 1, b[0].center);
    HandleFingerDown(f.w, 2, b[3].center + Vec2{b[3].radius * 1.1f, 0.0f}); // just outside, within hitScale
    REQUIRE(f.RunTick().buttons == (nuts_bolts::ButtonJump | nuts_bolts::ButtonAction2));

    // Sliding off a button releases it; sliding onto another presses that one.
    HandleFingerMove(f.w, 1, b[1].center);
    REQUIRE(f.RunTick().buttons == (nuts_bolts::ButtonPick | nuts_bolts::ButtonAction2));
    HandleFingerUp(f.w, 2);
    REQUIRE(f.RunTick().buttons == nuts_bolts::ButtonPick);
}

TEST_CASE("stick and buttons work together, and the stick finger never presses buttons", "[input][touch]") {
    TouchFixture f;
    const auto& b = f.layout.buttons;
    HandleFingerDown(f.w, 1, Vec2{150.0f, 550.0f});
    HandleFingerDown(f.w, 2, b[0].center);
    REQUIRE(f.RunTick().buttons == nuts_bolts::ButtonJump);

    HandleFingerMove(f.w, 1, b[2].center); // the stick finger drags across a button
    const InputFrame frame = f.RunTick();
    REQUIRE(frame.buttons == nuts_bolts::ButtonJump);
    REQUIRE(frame.moveX == 127);
}

TEST_CASE("a second finger in the stick zone does not steal the stick", "[input][touch]") {
    TouchFixture f;
    HandleFingerDown(f.w, 1, Vec2{100.0f, 500.0f});
    HandleFingerDown(f.w, 2, Vec2{300.0f, 300.0f});
    (void)f.RunTick();
    REQUIRE(f.GetStick().base == Vec2{100.0f, 500.0f});
    HandleFingerUp(f.w, 1);
    (void)f.RunTick();
    REQUIRE_FALSE(f.GetStick().isActive); // finger 2 stays a plain finger
    HandleFingerDown(f.w, 3, Vec2{120.0f, 520.0f});
    (void)f.RunTick();
    REQUIRE(f.GetStick().base == Vec2{120.0f, 520.0f});
}

TEST_CASE("only players with a TouchBinding receive touch input", "[input][touch][ecs]") {
    TouchFixture f(3);
    HandleFingerDown(f.w, 1, f.layout.buttons[0].center);
    (void)f.RunTick();
    auto frames = f.RunPlayers();
    REQUIRE(frames[0].buttons == nuts_bolts::ButtonJump);
    REQUIRE(frames[1] == InputFrame{});
    REQUIRE(frames[2] == InputFrame{});

    // Rebinding is just moving the component.
    Entity p0{};
    Entity p2{};
    f.w.Query<LocalPlayer>().Each([&](Entity e, LocalPlayer& p) {
        if (p.index == 0) p0 = e;
        if (p.index == 2) p2 = e;
    });
    f.w.Remove<TouchBinding>(p0);
    f.w.Add<TouchBinding>(p2);
    (void)f.RunTick();
    frames = f.RunPlayers();
    REQUIRE(frames[0] == InputFrame{});
    REQUIRE(frames[2].buttons == nuts_bolts::ButtonJump);
}

TEST_CASE("readPlayerInputSystem copies each tick's input into PlayerInput", "[input][ecs]") {
    World w;
    w.RegisterComponent<PlayerInput>("PlayerInput");
    const Entity a = w.SpawnWith(PlayerInput{0, {}, {}});
    const Entity b = w.SpawnWith(PlayerInput{3, {}, {}}); // no input for player 3 this tick

    const std::array<InputFrame, 2> tick1{InputFrame{10, 0, nuts_bolts::ButtonJump, 0}, InputFrame{}};
    ReadPlayerInputSystem(w, TickContext{0, 0.1f, tick1});
    REQUIRE(w.Get<PlayerInput>(a)->current == tick1[0]);
    REQUIRE(w.Get<PlayerInput>(b)->current == InputFrame{});

    const std::array<InputFrame, 1> tick2{InputFrame{0, 0, 0, 0}};
    ReadPlayerInputSystem(w, TickContext{1, 0.1f, tick2});
    const PlayerInput& in = *w.Get<PlayerInput>(a);
    REQUIRE(in.previous == tick1[0]);
    REQUIRE(in.current == InputFrame{});
    REQUIRE_FALSE(nuts_bolts::IsJustPressed(in.current, in.previous, nuts_bolts::ButtonJump));
}

TEST_CASE("touch input never allocates once warmed up", "[input][touch][ecs]") {
    TouchFixture f;
    auto step = [&](nuts_bolts::u64 i) {
        HandleFingerDown(f.w, i % 12, Vec2{static_cast<nuts_bolts::f32>(i % 1280), 500.0f});
        HandleFingerMove(f.w, i % 12, Vec2{static_cast<nuts_bolts::f32>((i * 7) % 1280), 400.0f});
        (void)f.RunTick();
        if (i % 3 == 0) HandleFingerUp(f.w, (i + 5) % 12);
        if (i % 97 == 0) ClearTouchFingers(f.w);
    };
    for (nuts_bolts::u64 i = 0; i < 200; ++i) {
        step(i); // warm-up: the Finger archetype, its chunk and every query cache entry exist
    }
    nuts_bolts::test::AllocScope scope;
    for (nuts_bolts::u64 i = 200; i < 1200; ++i) {
        step(i);
    }
    REQUIRE(scope.CountSinceStart() == 0);
}
