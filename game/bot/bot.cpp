#include "bot/bot.hpp"

#include <box2d/box2d.h>

#include <algorithm>
#include <cmath>

#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "event/ghosts.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_components.hpp"

namespace prosthetic::game {

namespace {

constexpr f32 kRhythmOn = 0.45f;    // seconds an action key is held
constexpr f32 kRhythmOff = 0.15f;   // pause before the next key
constexpr f32 kStuckJump = 0.8f;    // stuck this long: jump
constexpr f32 kStuckReverse = 2.2f; // stuck this long: back up
constexpr f32 kReverseFor = 0.6f;
constexpr f32 kEdgeMargin = 1.2f;    // ring and sumo: closer than this to the edge, head back in
constexpr f32 kPusherHopNear = 0.6f; // bridge: jump when a pusher is this far ahead...
constexpr f32 kPusherHopFar = 2.4f;  // ...up to this far

i8 steer(f32 dx, f32 deadZone = 0.3f) {
    return dx > deadZone ? kAxisMax : (dx < -deadZone ? static_cast<i8>(-kAxisMax) : i8{0});
}

struct BotView {
    Vec2 pos;
    Vec2 vel;
    bool grounded = false;
};

// Holds each action key in turn so every bound part gets used.
void rhythm(BotBrain& bot, InputFrame& f, f32 dt) {
    bot.actionTime += dt;
    if (bot.actionTime >= kRhythmOn + kRhythmOff) {
        bot.actionTime = 0.0f;
        bot.actionKey = static_cast<u8>((bot.actionKey + 1u) % kActionButtonCount);
    }
    if (bot.actionTime < kRhythmOn) {
        f.buttons |= actionButton(bot.actionKey);
    }
}

// Jumps when it has not moved the way it is steering for a while, and backs up if that fails.
// On a platform half wide (half > 0), never backs up over the edge it is near.
void unstick(BotBrain& bot, const BotView& me, InputFrame& f, f32 dt, f32 half) {
    const bool nearEdge = half > 0.0f && std::fabs(me.pos.x) > half - kEdgeMargin;
    const bool reverseOutwards =
        nearEdge && ((f.moveX > 0 && me.pos.x < 0.0f) || (f.moveX < 0 && me.pos.x > 0.0f));
    if (bot.reverse != 0 && reverseOutwards) {
        bot.reverse = 0;
        bot.stuckTime = 0.0f;
    }
    if (bot.reverse != 0) {
        bot.stuckTime -= dt;
        f.moveX = static_cast<i8>(-f.moveX);
        if (bot.stuckTime <= kStuckReverse - kReverseFor) {
            bot.reverse = 0;
            bot.stuckTime = 0.0f;
        }
        return;
    }
    const bool trying = f.moveX != 0;
    const bool moving = (f.moveX > 0 && me.vel.x > 0.6f) || (f.moveX < 0 && me.vel.x < -0.6f);
    bot.stuckTime = trying && !moving ? bot.stuckTime + dt : 0.0f;
    if (bot.stuckTime > kStuckJump && me.grounded) {
        f.buttons |= kButtonJump;
    }
    if (bot.stuckTime > kStuckReverse && !reverseOutwards) {
        bot.reverse = 1;
    }
}

void thinkBridge(ecs::World& w, const BotView& me, InputFrame& f) {
    f.moveX = kAxisMax;
    for (const auto& gap : kBridgeGaps) {
        if (me.pos.x > gap[0] - 2.4f && me.pos.x < gap[0] - 0.4f && me.grounded) {
            f.buttons |= kButtonJump; // hop the gap
        }
    }
    // Hop a pusher just ahead instead of walking into it until it shoves the rig back.
    w.query<KinematicPath, physics::Pose>().each([&](ecs::Entity, const KinematicPath& path,
                                                     const physics::Pose& p) {
        const f32 ahead = p.position.x - me.pos.x;
        if (path.kind == PathKind::Pusher && ahead > kPusherHopNear && ahead < kPusherHopFar && me.grounded) {
            f.buttons |= kButtonJump;
        }
    });
}

// Ring and sumo: push the nearest rival, back off the edge of a platform half wide.
void thinkPush(ecs::World& w, BotBrain& bot, const BotView& me, InputFrame& f, f32 half) {
    // Nearest standing rival.
    f32 best = 1e9f;
    Vec2 target = Vec2{0.0f, 0.0f};
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (c.player == bot.player || !w.alive(c.rig)) {
            return;
        }
        const Vec2 p = w.get<physics::Pose>(c.rig)->position;
        const f32 d = lengthSq(p - me.pos);
        if (d < best) {
            best = d;
            target = p;
        }
    });
    if (std::fabs(me.pos.x) > half - kEdgeMargin) {
        f.moveX = steer(-me.pos.x); // back from the edge first
        return;
    }
    f.moveX = steer(target.x - me.pos.x);
    if (best < 9.0f && me.grounded && bot.rng.nextBelow(30) == 0) {
        f.buttons |= kButtonJump;
    }
}

void thinkHeist(ecs::World& w, BotBrain& bot, const BotView& me, InputFrame& f) {
    const HeistState& h = ecs::singleton<HeistState>(w);
    const Vec2 ball = w.get<physics::Pose>(h.ball)->position;
    // Any goal pays the last toucher, so push the crown towards the nearer one.
    const f32 side = ball.x > 0.5f ? 1.0f : (ball.x < -0.5f ? -1.0f : (bot.player % 2 == 0 ? 1.0f : -1.0f));
    const f32 behind = ball.x - side * 1.4f; // where to stand to push it goal-wards
    const bool wrongSide = (me.pos.x - ball.x) * side > 0.0f;
    if (wrongSide) {
        f.moveX = steer(behind - me.pos.x);
        if (std::fabs(me.pos.x - ball.x) < 2.0f && me.grounded) {
            f.buttons |= kButtonJump; // hop over the ball to get behind it
        }
    } else {
        f.moveX = steer(ball.x + side * 0.5f - me.pos.x);
    }
    if (ball.y > me.pos.y + 1.5f && std::fabs(ball.x - me.pos.x) < 2.5f && me.grounded) {
        f.buttons |= kButtonJump;
    }
}

// A bot ghost floats over the rival in the lead (furthest on the bridge, else the nearest
// rig to the middle) and drops whenever it is above them.
InputFrame thinkGhost(ecs::World& w, BotBrain& bot) {
    InputFrame f{};
    const Ghost* ghost = findGhost(w, bot.player);
    if (ghost == nullptr) {
        return f;
    }
    const bool bridge = eventClock(w).id == EventId::Bridge;
    f32 best = -1e9f;
    Vec2 target = ghost->pos;
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (c.player == bot.player || !w.alive(c.rig)) {
            return;
        }
        const Vec2 p = w.get<physics::Pose>(c.rig)->position;
        const f32 score = bridge ? p.x : -std::fabs(p.x);
        if (score > best) {
            best = score;
            target = p;
        }
    });
    const f32 lead = bridge ? 1.5f : 0.0f; // drop just ahead of a runner
    f.moveX = steer(target.x + lead - ghost->pos.x);
    f.moveY = steer(target.y + 4.0f - ghost->pos.y);
    if (std::fabs(target.x + lead - ghost->pos.x) < 0.8f) {
        f.buttons |= actionButton(0);
    }
    return f;
}

InputFrame thinkMasher(BotBrain& bot, f32 dt) {
    bot.moveTime -= dt;
    if (bot.moveTime <= 0.0f) {
        bot.moveTime = bot.rng.range(0.2f, 0.6f);
        InputFrame f{};
        constexpr i8 kMoves[3] = {static_cast<i8>(-kAxisMax), 0, kAxisMax};
        f.moveX = kMoves[bot.rng.nextBelow(3)];
        for (int k = 0; k < kActionButtonCount; ++k) {
            if (bot.rng.nextBelow(2) == 0) {
                f.buttons |= actionButton(k);
            }
        }
        if (bot.rng.nextBelow(5) == 0) {
            f.buttons |= kButtonJump;
        }
        bot.held = f;
    }
    return bot.held;
}

} // namespace

BotBrain makeBot(BotKind kind, u8 player, u64 seed) {
    return BotBrain{kind, player, 0, 0, Pcg32(seed, 0xb07u + player), 0.0f, 0.0f, 0.0f, InputFrame{}};
}

InputFrame botThink(ecs::World& w, BotBrain& bot, f32 dt) {
    const Contestant* c = findContestant(w, bot.player);
    if (c == nullptr || eventClock(w).started == 0) {
        return InputFrame{};
    }
    if (!w.alive(c->rig)) {
        return bot.kind == BotKind::Masher ? thinkMasher(bot, dt) : thinkGhost(w, bot);
    }
    if (bot.kind == BotKind::Masher) {
        return thinkMasher(bot, dt);
    }
    const b2BodyId body = w.get<physics::RigidBody>(c->rig)->id;
    const BotView me{w.get<physics::Pose>(c->rig)->position, physics::toVec2(b2Body_GetLinearVelocity(body)),
                     w.get<Rig>(c->rig)->grounded != 0};
    InputFrame f{};
    f32 half = 0.0f; // the platform's half width, where there is an edge to fall off
    switch (eventClock(w).id) {
    case EventId::Bridge:
        thinkBridge(w, me, f);
        break;
    case EventId::Ring:
        half = ecs::singleton<RingState>(w).half;
        thinkPush(w, bot, me, f, half);
        break;
    case EventId::Sumo:
        half = ecs::singleton<ActiveTuning>(w).value.sumo.halfWidth;
        thinkPush(w, bot, me, f, half);
        break;
    case EventId::Heist:
        thinkHeist(w, bot, me, f);
        break;
    case EventId::Count:
        break;
    }
    unstick(bot, me, f, dt, half);
    rhythm(bot, f, dt);
    return f;
}

} // namespace prosthetic::game
