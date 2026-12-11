#include <catch2/catch_test_macros.hpp>

#include "alloc_counter.hpp"
#include "core/input_frame.hpp"
#include "input/touch_controls.hpp"

using po::InputFrame;
using po::Vec2;
using po::input::TouchControls;
using po::input::TouchLayout;

namespace {

TouchLayout layout() {
    return TouchLayout::standard(1280.0f, 720.0f);
}

} // namespace

TEST_CASE("standard layout keeps every button on screen and off the stick zone", "[input][touch]") {
    const TouchLayout l = layout();
    for (const po::input::TouchButton& b : l.buttons) {
        REQUIRE(b.center.x - b.radius >= l.stickZoneRight);
        REQUIRE(b.center.x + b.radius <= l.width);
        REQUIRE(b.center.y - b.radius >= 0.0f);
        REQUIRE(b.center.y + b.radius <= l.height);
    }
    // Hit areas must not overlap, or one thumb would press two buttons.
    for (std::size_t i = 0; i < l.buttons.size(); ++i) {
        for (std::size_t j = i + 1; j < l.buttons.size(); ++j) {
            const po::f32 reach = (l.buttons[i].radius + l.buttons[j].radius) * l.hitScale;
            REQUIRE(po::lengthSq(l.buttons[i].center - l.buttons[j].center) > reach * reach);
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

TEST_CASE("no fingers means a neutral frame", "[input][touch]") {
    TouchControls t(layout());
    REQUIRE(t.sample() == InputFrame{});
    REQUIRE_FALSE(t.stickActive());
}

TEST_CASE("a finger on the left becomes a floating stick", "[input][touch]") {
    TouchControls t(layout());
    const po::f32 r = t.layout().stickRadius;
    const Vec2 base{200.0f, 500.0f};
    t.fingerDown(7, base);
    REQUIRE(t.stickActive());
    REQUIRE(t.stickBase() == base);
    REQUIRE(t.sample() == InputFrame{}); // no deflection yet

    t.fingerMove(7, base + Vec2{r, 0.0f});
    REQUIRE(t.sample().moveX == 127);
    REQUIRE(t.sample().moveY == 0);

    t.fingerMove(7, base + Vec2{0.0f, -r * 0.5f}); // screen up
    REQUIRE(t.sample().moveX == 0);
    REQUIRE(t.sample().moveY == 64);

    t.fingerMove(7, base + Vec2{-3.0f * r, 0.0f}); // beyond the radius clamps
    REQUIRE(t.sample().moveX == -127);
    REQUIRE(t.stickKnob() == base + Vec2{-r, 0.0f});

    t.fingerUp(7);
    REQUIRE_FALSE(t.stickActive());
    REQUIRE(t.sample() == InputFrame{});
}

TEST_CASE("small stick movements fall in the dead zone", "[input][touch]") {
    TouchControls t(layout());
    const po::f32 r = t.layout().stickRadius;
    t.fingerDown(1, Vec2{200.0f, 500.0f});
    t.fingerMove(1, Vec2{200.0f + r * 0.1f, 500.0f});
    REQUIRE(t.sample().moveX == 0);
}

TEST_CASE("buttons are held while a finger is on them", "[input][touch]") {
    TouchControls t(layout());
    const auto& b = t.layout().buttons;
    t.fingerDown(1, b[0].center);
    t.fingerDown(2, b[3].center + Vec2{b[3].radius * 1.1f, 0.0f}); // just outside, within hitScale
    REQUIRE(t.sample().buttons == (po::kButtonJump | po::kButtonAction2));
    REQUIRE(t.buttonHeld(0));
    REQUIRE_FALSE(t.buttonHeld(1));
    REQUIRE_FALSE(t.buttonHeld(99));

    // Sliding off a button releases it; sliding onto another presses that one.
    t.fingerMove(1, b[1].center);
    REQUIRE(t.sample().buttons == (po::kButtonPick | po::kButtonAction2));
    t.fingerUp(2);
    REQUIRE(t.sample().buttons == po::kButtonPick);
}

TEST_CASE("stick and buttons work together, and the stick finger never presses buttons", "[input][touch]") {
    TouchControls t(layout());
    const auto& b = t.layout().buttons;
    t.fingerDown(1, Vec2{150.0f, 550.0f});
    t.fingerDown(2, b[0].center);
    const InputFrame f = t.sample();
    REQUIRE(f.buttons == po::kButtonJump);

    t.fingerMove(1, b[2].center); // the stick finger drags across a button
    REQUIRE_FALSE(t.buttonHeld(2));
    REQUIRE(t.sample().moveX == 127);
}

TEST_CASE("a second finger in the stick zone does not steal the stick", "[input][touch]") {
    TouchControls t(layout());
    t.fingerDown(1, Vec2{100.0f, 500.0f});
    t.fingerDown(2, Vec2{300.0f, 300.0f});
    REQUIRE(t.stickBase() == Vec2{100.0f, 500.0f});
    t.fingerUp(1);
    REQUIRE_FALSE(t.stickActive()); // finger 2 stays a plain (button) finger
    t.fingerDown(3, Vec2{120.0f, 520.0f});
    REQUIRE(t.stickBase() == Vec2{120.0f, 520.0f});
}

TEST_CASE("unknown ids, repeated downs, overflow and reset", "[input][touch]") {
    TouchControls t(layout());
    t.fingerMove(42, Vec2{1.0f, 1.0f});
    t.fingerUp(42);
    REQUIRE(t.fingerCount() == 0);

    t.fingerDown(1, Vec2{100.0f, 500.0f});
    t.fingerDown(1, Vec2{150.0f, 500.0f}); // treated as a move
    REQUIRE(t.fingerCount() == 1);
    REQUIRE(t.stickBase() == Vec2{100.0f, 500.0f});

    for (po::u64 id = 2; id < 20; ++id) {
        t.fingerDown(id, Vec2{700.0f, 100.0f});
    }
    REQUIRE(t.fingerCount() == TouchControls::kMaxFingers);

    t.reset();
    REQUIRE(t.fingerCount() == 0);
    REQUIRE_FALSE(t.stickActive());
    REQUIRE(t.sample() == InputFrame{});
}

TEST_CASE("touch handling never allocates", "[input][touch]") {
    TouchControls t(layout());
    po::test::AllocScope scope;
    for (po::u64 i = 0; i < 1000; ++i) {
        t.fingerDown(i % 12, Vec2{static_cast<po::f32>(i % 1280), 500.0f});
        t.fingerMove(i % 12, Vec2{static_cast<po::f32>((i * 7) % 1280), 400.0f});
        (void)t.sample();
        if (i % 3 == 0) t.fingerUp((i + 5) % 12);
    }
    REQUIRE(scope.count() == 0);
}
