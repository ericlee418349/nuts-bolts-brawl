#include "input/touch_controls.hpp"

#include <cmath>

namespace po::input {

TouchLayout TouchLayout::standard(f32 width, f32 height) {
    // Designed at 1280x720; u converts design pixels to layout units.
    const f32 u = height / 720.0f;
    const f32 right = width;
    const f32 bottom = height;
    auto at = [&](f32 fromRight, f32 fromBottom, f32 radius, u8 mask) {
        return TouchButton{Vec2{right - fromRight * u, bottom - fromBottom * u}, radius * u, mask};
    };

    TouchLayout l;
    l.width = width;
    l.height = height;
    l.stickZoneRight = width * 0.45f;
    l.stickRadius = 90.0f * u;
    l.deadZone = 0.15f;
    l.hitScale = 1.2f;
    l.buttons = {
        at(130.0f, 130.0f, 72.0f, kButtonJump),    // big thumb button, bottom right
        at(290.0f, 90.0f, 50.0f, kButtonPick),     // left of jump
        at(400.0f, 280.0f, 44.0f, kButtonAction1), // action row above, left to right
        at(295.0f, 300.0f, 44.0f, kButtonAction2), at(190.0f, 320.0f, 44.0f, kButtonAction3),
        at(85.0f, 340.0f, 44.0f, kButtonAction4),
    };
    return l;
}

u32 TouchControls::find(FingerId id) const {
    for (u32 i = 0; i < fingers_.size(); ++i) {
        if (fingers_[i].id == id) {
            return i;
        }
    }
    return fingers_.size();
}

void TouchControls::fingerDown(FingerId id, Vec2 pos) {
    if (find(id) != fingers_.size()) {
        fingerMove(id, pos);
        return;
    }
    if (fingers_.full()) {
        return;
    }
    fingers_.push_back(Finger{id, pos});
    if (!hasStick_ && pos.x < layout_.stickZoneRight) {
        hasStick_ = true;
        stickFinger_ = id;
        stickBase_ = pos;
    }
}

void TouchControls::fingerMove(FingerId id, Vec2 pos) {
    const u32 i = find(id);
    if (i != fingers_.size()) {
        fingers_[i].pos = pos;
    }
}

void TouchControls::fingerUp(FingerId id) {
    const u32 i = find(id);
    if (i == fingers_.size()) {
        return;
    }
    fingers_.eraseSwap(i);
    if (hasStick_ && stickFinger_ == id) {
        hasStick_ = false;
    }
}

void TouchControls::reset() {
    fingers_.clear();
    hasStick_ = false;
}

Vec2 TouchControls::stickDelta() const {
    const u32 i = find(stickFinger_);
    return hasStick_ && i != fingers_.size() ? fingers_[i].pos - stickBase_ : Vec2{};
}

Vec2 TouchControls::stickKnob() const {
    const Vec2 d = stickDelta();
    const f32 lenSq = lengthSq(d);
    const f32 r = layout_.stickRadius;
    if (lenSq <= r * r) {
        return stickBase_ + d;
    }
    return stickBase_ + d * (r / std::sqrt(lenSq));
}

bool TouchControls::buttonHeld(u32 index) const {
    if (index >= kTouchButtonCount) {
        return false;
    }
    const TouchButton& b = layout_.buttons[index];
    const f32 hitR = b.radius * layout_.hitScale;
    for (const Finger& f : fingers_) {
        if (hasStick_ && f.id == stickFinger_) {
            continue; // the stick finger never presses buttons, even if it slides over one
        }
        if (lengthSq(f.pos - b.center) <= hitR * hitR) {
            return true;
        }
    }
    return false;
}

InputFrame TouchControls::sample() const {
    InputFrame frame;
    if (hasStick_ && layout_.stickRadius > 0.0f) {
        const Vec2 d = stickDelta();
        const f32 r = layout_.stickRadius;
        if (lengthSq(d) >= (layout_.deadZone * r) * (layout_.deadZone * r)) {
            frame.moveX = axisFromFloat(d.x / r);
            frame.moveY = axisFromFloat(-d.y / r); // screen +y is down, InputFrame +y is up
        }
    }
    for (u32 i = 0; i < kTouchButtonCount; ++i) {
        if (buttonHeld(i)) {
            frame.buttons = static_cast<u8>(frame.buttons | layout_.buttons[i].mask);
        }
    }
    return frame;
}

} // namespace po::input
