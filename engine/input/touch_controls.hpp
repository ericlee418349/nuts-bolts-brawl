#pragma once

#include <array>

#include "core/fixed_vector.hpp"
#include "core/input_frame.hpp"
#include "core/math.hpp"
#include "core/types.hpp"

namespace po::input {

// An on-screen button. Coordinates are in the layout's space (render coordinates, +y down).
struct TouchButton {
    Vec2 center;
    f32 radius;
    u8 mask; // InputFrame button bit(s) this button sets
};

inline constexpr u32 kTouchButtonCount = 6;

struct TouchLayout {
    f32 width = 0.0f;
    f32 height = 0.0f;
    // A finger that lands left of this x (and finds the stick free) becomes the stick.
    f32 stickZoneRight = 0.0f;
    // Distance from the stick base that maps to full deflection.
    f32 stickRadius = 0.0f;
    // Deflection below this fraction of stickRadius reads as zero.
    f32 deadZone = 0.0f;
    // Touches count as inside a button up to radius * hitScale, so slightly missed presses work.
    f32 hitScale = 1.0f;
    std::array<TouchButton, kTouchButtonCount> buttons{};

    // Floating stick on the left 45%, jump/pick and the four action buttons on the right.
    // Sizes scale with height, so the layout keeps its proportions on any screen.
    static TouchLayout standard(f32 width, f32 height);
};

// Turns raw finger events into an InputFrame: a floating virtual stick (its base is wherever
// the finger landed) plus hold-to-press buttons. Platform-independent and allocation-free;
// the platform layer feeds it finger events already converted to layout coordinates.
class TouchControls {
public:
    using FingerId = u64;
    static constexpr u32 kMaxFingers = 10;

    explicit TouchControls(const TouchLayout& layout) : layout_(layout) {}

    // A down for an id that is already tracked is treated as a move. Fingers beyond
    // kMaxFingers are ignored until one lifts.
    void fingerDown(FingerId id, Vec2 pos);
    // Ignored for untracked ids.
    void fingerMove(FingerId id, Vec2 pos);
    // Ignored for untracked ids.
    void fingerUp(FingerId id);
    // Releases every finger (e.g. when the window loses focus or the app is backgrounded,
    // since the matching finger-up events may never arrive).
    void reset();

    [[nodiscard]] InputFrame sample() const;

    // For drawing the overlay.
    [[nodiscard]] const TouchLayout& layout() const { return layout_; }
    [[nodiscard]] bool stickActive() const { return hasStick_; }
    [[nodiscard]] Vec2 stickBase() const { return stickBase_; }
    // The stick finger's position, clamped to stickRadius around the base.
    [[nodiscard]] Vec2 stickKnob() const;
    [[nodiscard]] bool buttonHeld(u32 index) const;
    [[nodiscard]] u32 fingerCount() const { return fingers_.size(); }

private:
    struct Finger {
        FingerId id;
        Vec2 pos;
    };

    // Index into fingers_, or fingers_.size() if absent.
    u32 find(FingerId id) const;
    Vec2 stickDelta() const;

    TouchLayout layout_;
    FixedVector<Finger, kMaxFingers> fingers_;
    FingerId stickFinger_ = 0;
    bool hasStick_ = false;
    Vec2 stickBase_{};
};

} // namespace po::input
