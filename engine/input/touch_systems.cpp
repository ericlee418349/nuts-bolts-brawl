#include "input/touch_systems.hpp"

#include <cmath>

#include "core/fixed_vector.hpp"
#include "ecs/world.hpp"

namespace nuts_bolts::input {

using ecs::Entity;
using ecs::TickContext;
using ecs::World;

void registerInputComponents(World& w) {
    w.registerComponent<LocalPlayer>("LocalPlayer");
    w.registerComponent<PlayerInputState>("PlayerInputState");
    w.registerComponent<KeyboardBinding>("KeyboardBinding");
    w.registerComponent<GamepadBinding>("GamepadBinding");
    w.registerComponent<TouchBinding>("TouchBinding");
    w.registerComponent<GamepadDevice>("GamepadDevice");
    w.registerComponent<Finger>("Finger");
    w.registerComponent<TouchStick>("TouchStick");
    w.registerComponent<TouchButton>("TouchButton");
}

TouchLayout TouchLayout::standard(f32 width, f32 height) {
    const f32 u = height / 720.0f; // design pixels -> layout units
    auto at = [&](f32 fromRight, f32 fromBottom, f32 radius, u8 mask) {
        return TouchButtonDesc{Vec2{width - fromRight * u, height - fromBottom * u}, radius * u, mask};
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

void spawnTouchControls(World& w, const TouchLayout& l) {
    const Vec2 rest{l.stickZoneRight * 0.4f, l.height * 0.72f};
    w.spawnWith(TouchStick{l.stickZoneRight, l.stickRadius, l.deadZone, rest, false, false, Entity{}, rest,
                           rest, 0, 0});
    for (const TouchButtonDesc& b : l.buttons) {
        w.spawnWith(TouchButton{b.center, b.radius, l.hitScale, b.mask, false});
    }
}

void spawnLocalPlayers(World& w, u32 count, u32 keyboardSchemes) {
    for (u32 i = 0; i < count && i < kMaxLocalPlayers; ++i) {
        const Entity e = w.spawnWith(LocalPlayer{static_cast<u8>(i)}, PlayerInputState{},
                                     GamepadBinding{static_cast<u8>(i)});
        if (i < keyboardSchemes) {
            w.add<KeyboardBinding>(e, KeyboardBinding{static_cast<u8>(i)});
        }
        if (i == 0) {
            w.add<TouchBinding>(e);
        }
    }
}

namespace {

// The Finger entity with this platform id, or a null handle.
Entity findFinger(World& w, u64 id) {
    Entity found{};
    w.query<Finger>().each([&](Entity e, Finger& f) {
        if (f.id == id) {
            found = e;
        }
    });
    return found;
}

} // namespace

void handleFingerDown(World& w, u64 id, Vec2 pos) {
    if (const Entity e = findFinger(w, id); !e.isNull()) {
        w.get<Finger>(e)->position = pos;
        return;
    }
    if (w.query<Finger>().count() >= kMaxFingers) {
        return;
    }
    w.spawnWith(Finger{id, pos, pos, true});
}

void handleFingerMove(World& w, u64 id, Vec2 pos) {
    if (const Entity e = findFinger(w, id); !e.isNull()) {
        w.get<Finger>(e)->position = pos;
    }
}

void handleFingerUp(World& w, u64 id) {
    if (const Entity e = findFinger(w, id); !e.isNull()) {
        w.destroy(e);
    }
}

void clearTouchFingers(World& w) {
    FixedVector<Entity, kMaxFingers> doomed;
    w.query<Finger>().each([&](Entity e, Finger&) {
        if (!doomed.isFull()) {
            doomed.push_back(e);
        }
    });
    for (const Entity e : doomed) {
        w.destroy(e);
    }
}

void clearPlayerInputSystem(World& w, const TickContext&) {
    w.query<PlayerInputState>().each([](Entity, PlayerInputState& s) { s.frame = InputFrame{}; });
}

void updateTouchStickSystem(World& w, const TickContext&) {
    w.query<TouchStick>().each([&](Entity, TouchStick& s) {
        if (s.isActive && !w.isAlive(s.finger)) {
            s.isActive = false; // its finger lifted
        }
        // Fresh fingers in query order (not touch order: removals reorder the table); the first
        // one in the zone claims a free stick.
        w.query<Finger>().each([&](Entity e, Finger& f) {
            if (!f.isNew) {
                return;
            }
            f.isNew = false;
            s.hasSeenTouch = true;
            if (!s.isActive && f.startPosition.x < s.zoneRightEdge) {
                s.isActive = true;
                s.finger = e;
                s.base = f.startPosition;
            }
        });

        s.moveX = 0;
        s.moveY = 0;
        s.knob = s.base;
        if (!s.isActive || s.radius <= 0.0f) {
            return;
        }
        const Vec2 d = w.get<Finger>(s.finger)->position - s.base;
        const f32 lenSq = lengthSq(d);
        s.knob = lenSq <= s.radius * s.radius ? s.base + d : s.base + d * (s.radius / std::sqrt(lenSq));
        const f32 dead = s.deadZone * s.radius;
        if (lenSq >= dead * dead) {
            s.moveX = axisFromFloat(d.x / s.radius);
            s.moveY = axisFromFloat(-d.y / s.radius); // screen +y is down, InputFrame +y is up
        }
    });
}

void updateTouchButtonSystem(World& w, const TickContext&) {
    Entity stickFinger{};
    w.query<TouchStick>().each([&](Entity, TouchStick& s) {
        if (s.isActive) {
            stickFinger = s.finger;
        }
    });
    w.query<TouchButton>().each([&](Entity, TouchButton& b) {
        const f32 hitR = b.radius * b.hitScale;
        b.isHeld = false;
        w.query<Finger>().each([&](Entity e, Finger& f) {
            // The stick finger never presses buttons, even when it slides over one.
            if (e != stickFinger && lengthSq(f.position - b.center) <= hitR * hitR) {
                b.isHeld = true;
            }
        });
    });
}

InputFrame getTouchInputFrame(World& w) {
    InputFrame frame;
    w.query<TouchStick>().each([&](Entity, TouchStick& s) {
        frame.moveX = s.moveX;
        frame.moveY = s.moveY;
    });
    w.query<TouchButton>().each([&](Entity, TouchButton& b) {
        if (b.isHeld) {
            frame.buttons = static_cast<u8>(frame.buttons | b.mask);
        }
    });
    return frame;
}

bool hasSeenTouch(World& w) {
    bool hasSeen = false;
    w.query<TouchStick>().each([&](Entity, TouchStick& s) { hasSeen = hasSeen || s.hasSeenTouch; });
    return hasSeen;
}

void mergeTouchInputSystem(World& w, const TickContext&) {
    const InputFrame touch = getTouchInputFrame(w);
    w.query<PlayerInputState, TouchBinding>().each(
        [&](Entity, PlayerInputState& s, TouchBinding&) { s.frame = mergeInputFrames(s.frame, touch); });
}

void collectInputFrames(World& w, std::span<InputFrame> out) {
    w.query<LocalPlayer, PlayerInputState>().each([&](Entity, LocalPlayer& p, PlayerInputState& s) {
        if (p.index < out.size()) {
            out[p.index] = s.frame;
        }
    });
}

} // namespace nuts_bolts::input
