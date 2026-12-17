#include "input/touch_systems.hpp"

#include <cmath>

#include "core/fixed_vector.hpp"
#include "ecs/world.hpp"

namespace nuts_bolts::input {

using ecs::Entity;
using ecs::TickContext;
using ecs::World;

void RegisterInputComponents(World& w) {
    w.RegisterComponent<LocalPlayer>("LocalPlayer");
    w.RegisterComponent<PlayerInputState>("PlayerInputState");
    w.RegisterComponent<KeyboardBinding>("KeyboardBinding");
    w.RegisterComponent<GamepadBinding>("GamepadBinding");
    w.RegisterComponent<TouchBinding>("TouchBinding");
    w.RegisterComponent<GamepadDevice>("GamepadDevice");
    w.RegisterComponent<Finger>("Finger");
    w.RegisterComponent<TouchStick>("TouchStick");
    w.RegisterComponent<TouchButton>("TouchButton");
}

TouchLayout TouchLayout::Standard(f32 width, f32 height) {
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
        at(130.0f, 130.0f, 72.0f, ButtonJump),    // big thumb button, bottom right
        at(290.0f, 90.0f, 50.0f, ButtonPick),     // left of jump
        at(400.0f, 280.0f, 44.0f, ButtonAction1), // action row above, left to right
        at(295.0f, 300.0f, 44.0f, ButtonAction2), at(190.0f, 320.0f, 44.0f, ButtonAction3),
        at(85.0f, 340.0f, 44.0f, ButtonAction4),
    };
    return l;
}

void SpawnTouchControls(World& w, const TouchLayout& l) {
    const Vec2 rest{l.stickZoneRight * 0.4f, l.height * 0.72f};
    w.SpawnWith(TouchStick{l.stickZoneRight, l.stickRadius, l.deadZone, rest, false, false, Entity{}, rest,
                           rest, 0, 0});
    for (const TouchButtonDesc& b : l.buttons) {
        w.SpawnWith(TouchButton{b.center, b.radius, l.hitScale, b.mask, false});
    }
}

void SpawnLocalPlayers(World& w, u32 count, u32 keyboardSchemes) {
    for (u32 i = 0; i < count && i < MAX_LOCAL_PLAYERS; ++i) {
        const Entity e = w.SpawnWith(LocalPlayer{static_cast<u8>(i)}, PlayerInputState{},
                                     GamepadBinding{static_cast<u8>(i)});
        if (i < keyboardSchemes) {
            w.Add<KeyboardBinding>(e, KeyboardBinding{static_cast<u8>(i)});
        }
        if (i == 0) {
            w.Add<TouchBinding>(e);
        }
    }
}

namespace {

// The Finger entity with this platform id, or a null handle.
Entity FindFinger(World& w, u64 id) {
    Entity found{};
    w.Query<Finger>().Each([&](Entity e, Finger& f) {
        if (f.id == id) {
            found = e;
        }
    });
    return found;
}

} // namespace

void HandleFingerDown(World& w, u64 id, Vec2 pos) {
    if (const Entity e = FindFinger(w, id); !e.IsNull()) {
        w.Get<Finger>(e)->position = pos;
        return;
    }
    if (w.Query<Finger>().Count() >= MAX_FINGERS) {
        return;
    }
    w.SpawnWith(Finger{id, pos, pos, true});
}

void HandleFingerMove(World& w, u64 id, Vec2 pos) {
    if (const Entity e = FindFinger(w, id); !e.IsNull()) {
        w.Get<Finger>(e)->position = pos;
    }
}

void HandleFingerUp(World& w, u64 id) {
    if (const Entity e = FindFinger(w, id); !e.IsNull()) {
        w.Destroy(e);
    }
}

void ClearTouchFingers(World& w) {
    FixedVector<Entity, MAX_FINGERS> doomed;
    w.Query<Finger>().Each([&](Entity e, Finger&) {
        if (!doomed.IsFull()) {
            doomed.push_back(e);
        }
    });
    for (const Entity e : doomed) {
        w.Destroy(e);
    }
}

void ClearPlayerInputSystem(World& w, const TickContext&) {
    w.Query<PlayerInputState>().Each([](Entity, PlayerInputState& s) { s.frame = InputFrame{}; });
}

void UpdateTouchStickSystem(World& w, const TickContext&) {
    w.Query<TouchStick>().Each([&](Entity, TouchStick& s) {
        if (s.isActive && !w.IsAlive(s.finger)) {
            s.isActive = false; // its finger lifted
        }
        // Fresh fingers in query order (not touch order: removals reorder the table); the first
        // one in the zone claims a free stick.
        w.Query<Finger>().Each([&](Entity e, Finger& f) {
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
        const Vec2 d = w.Get<Finger>(s.finger)->position - s.base;
        const f32 lenSq = LengthSq(d);
        s.knob = lenSq <= s.radius * s.radius ? s.base + d : s.base + d * (s.radius / std::sqrt(lenSq));
        const f32 dead = s.deadZone * s.radius;
        if (lenSq >= dead * dead) {
            s.moveX = AxisFromFloat(d.x / s.radius);
            s.moveY = AxisFromFloat(-d.y / s.radius); // screen +y is down, InputFrame +y is up
        }
    });
}

void UpdateTouchButtonSystem(World& w, const TickContext&) {
    Entity stickFinger{};
    w.Query<TouchStick>().Each([&](Entity, TouchStick& s) {
        if (s.isActive) {
            stickFinger = s.finger;
        }
    });
    w.Query<TouchButton>().Each([&](Entity, TouchButton& b) {
        const f32 hitR = b.radius * b.hitScale;
        b.isHeld = false;
        w.Query<Finger>().Each([&](Entity e, Finger& f) {
            // The stick finger never presses buttons, even when it slides over one.
            if (e != stickFinger && LengthSq(f.position - b.center) <= hitR * hitR) {
                b.isHeld = true;
            }
        });
    });
}

InputFrame GetTouchInputFrame(World& w) {
    InputFrame frame;
    w.Query<TouchStick>().Each([&](Entity, TouchStick& s) {
        frame.moveX = s.moveX;
        frame.moveY = s.moveY;
    });
    w.Query<TouchButton>().Each([&](Entity, TouchButton& b) {
        if (b.isHeld) {
            frame.buttons = static_cast<u8>(frame.buttons | b.mask);
        }
    });
    return frame;
}

bool HasSeenTouch(World& w) {
    bool hasSeen = false;
    w.Query<TouchStick>().Each([&](Entity, TouchStick& s) { hasSeen = hasSeen || s.hasSeenTouch; });
    return hasSeen;
}

void MergeTouchInputSystem(World& w, const TickContext&) {
    const InputFrame touch = GetTouchInputFrame(w);
    w.Query<PlayerInputState, TouchBinding>().Each(
        [&](Entity, PlayerInputState& s, TouchBinding&) { s.frame = MergeInputFrames(s.frame, touch); });
}

void CollectInputFrames(World& w, std::span<InputFrame> out) {
    w.Query<LocalPlayer, PlayerInputState>().Each([&](Entity, LocalPlayer& p, PlayerInputState& s) {
        if (p.index < out.size()) {
            out[p.index] = s.frame;
        }
    });
}

} // namespace nuts_bolts::input
