#include "bot/bot_think.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "bot/bot.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 kPusherHopNear = 0.6f; // bridge: jump when a pusher is this far ahead...
constexpr f32 kPusherHopFar = 2.4f;  // ...up to this far
constexpr f32 kBoulderBrace = 3.5f;  // hill: hold on when a boulder rolling down is this close...
constexpr f32 kBoulderHop = 1.8f;    // ...and hop it from this close (without suction feet)
constexpr f32 kBraceNear = 2.0f;     // a rival this close near the edge: stick the suction feet down

} // namespace

void thinkBridge(ecs::World& w, const BotView& me, InputFrame& f, BotIntent& intent) {
    f.moveX = kAxisMax;
    intent.wantsRush = true;
    for (const auto& gap : kBridgeGaps) {
        if (me.position.x > gap[0] - 2.4f && me.position.x < gap[0] - 0.4f && me.isGrounded) {
            f.buttons |= kButtonJump; // hop the gap
        }
        // Up to and over a gap, lift as well as push on.
        intent.wantsRise = intent.wantsRise || (me.position.x > gap[0] - 2.4f && me.position.x < gap[1]);
    }
    // Hop a pusher just ahead instead of walking into it until it shoves the rig back.
    w.query<KinematicPath, physics::Pose>().each(
        [&](ecs::Entity, const KinematicPath& path, const physics::Pose& p) {
            const f32 ahead = p.position.x - me.position.x;
            if (path.type == PathType::Pusher && ahead > kPusherHopNear && ahead < kPusherHopFar &&
                me.isGrounded) {
                f.buttons |= kButtonJump;
            }
        });
}

// Hill: up the slopes, lifting while on one; a boulder rolling down at the rig is held out
// against with suction feet, or hopped.
void thinkHill(ecs::World& w, const BotView& me, InputFrame& f, BotIntent& intent) {
    f.moveX = kAxisMax;
    intent.wantsRush = true;
    intent.wantsRise = me.position.x > kHillSlopes.front().x - 1.0f && me.position.x < kHillSlopes.back().x;
    w.query<Boulder, physics::Pose>().each([&](ecs::Entity, const Boulder&, const physics::Pose& p) {
        const f32 ahead = p.position.x - me.position.x;
        if (ahead < -0.5f || ahead > kBoulderBrace || p.position.y < me.position.y - 1.0f) {
            return;
        }
        intent.wantsBrace = true;
        if (ahead < kBoulderHop && me.isGrounded) {
            f.buttons |= kButtonJump;
        }
    });
}

// Ring: steps out from under the sweeper. Its low end passes near the middle of the platform;
// if that end will be within reach of the rig in the next half second, hop it when it is about
// to arrive, else walk away from it, unless away is over the edge of a platform of this halfWidth:
// then it stands its ground and hops the arm instead.
void dodgeSweeper(ecs::World& w, const BotBrain& bot, const BotView& me, InputFrame& f, f32 halfWidth) {
    const RingTuning& r = ecs::getSingleton<ActiveTuning>(w).value.levels.ring;
    const f32 speed = getSweepSpeed(r, getContestClock(w).time);
    w.query<KinematicPath, physics::Pose>().each(
        [&](ecs::Entity, const KinematicPath& path, const physics::Pose& p) {
            if (path.type != PathType::Sweeper) {
                return;
            }
            constexpr std::array<f32, 4> kLook{0.0f, 0.15f, 0.3f, 0.5f}; // seconds ahead
            for (const f32 ahead : kLook) {
                const f32 a = p.angle + speed * ahead;
                const Vec2 arm{std::cos(a) * r.sweeperHalfLength, std::sin(a) * r.sweeperHalfLength};
                const Vec2 low = arm.y < 0.0f ? path.anchor + arm : path.anchor - arm; // the lower end
                if (low.y > me.position.y + 1.6f || std::fabs(low.x - me.position.x) > 1.4f) {
                    continue;
                }
                const f32 away = me.position.x >= low.x ? 1.0f : -1.0f;
                const bool isAwayOffPlatform =
                    away * me.position.x > halfWidth - computePersonaEdgeMargin(bot, halfWidth);
                if (ahead <= 0.15f && me.isGrounded) {
                    f.buttons |= kButtonJump;
                } else if (!isAwayOffPlatform) {
                    f.moveX = steerToward(me.position.x - low.x, 0.0f); // away from where it will sweep
                }
                return;
            }
        });
}

// Ring and sumo: push the nearest rival, back off the edge of a platform of this halfWidth.
void thinkPush(ecs::World& w, BotBrain& bot, const BotView& me, InputFrame& f, f32 halfWidth,
               BotIntent& intent) {
    // Nearest standing rival; a prankster goes for the person instead when they are not much
    // further (within 1.5 times the distance).
    f32 best = 1e9f;
    Vec2 target = Vec2{0.0f, 0.0f};
    f32 person = 1e9f;
    Vec2 personAt = Vec2{0.0f, 0.0f};
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (c.player == bot.player || !w.isAlive(c.rig)) {
            return;
        }
        const Vec2 p = w.get<physics::Pose>(c.rig)->position;
        const f32 d = lengthSq(p - me.position);
        if (d < best) {
            best = d;
            target = p;
        }
        if (c.player == kPersonSeat) {
            person = d;
            personAt = p;
        }
    });
    if (bot.persona == Persona::Prankster && person < 2.25f * best) {
        best = person;
        target = personAt;
    }
    intent.rivalDistance = std::sqrt(best);
    intent.wantsBrace =
        std::fabs(me.position.x) > halfWidth - 2.0f * computePersonaEdgeMargin(bot, halfWidth) &&
        intent.rivalDistance < kBraceNear &&
        (target.x - me.position.x) * me.position.x < 0.0f; // the rival is on the inside, pushing out
    if (std::fabs(me.position.x) > halfWidth - computePersonaEdgeMargin(bot, halfWidth)) {
        f.moveX = steerToward(-me.position.x); // back from the edge first
        return;
    }
    if (bot.retreatSeconds > 0.0f) {
        // A coward that was just hit runs from whoever is nearest, towards the middle.
        const f32 away = me.position.x >= target.x ? 1.0f : -1.0f;
        const bool isAwayOffPlatform =
            away * me.position.x > halfWidth - 2.0f * computePersonaEdgeMargin(bot, halfWidth);
        f.moveX = steerToward(isAwayOffPlatform ? -me.position.x : away * 3.0f);
        intent.rivalDistance = 1e9f; // and does not swing while it runs
        return;
    }
    f.moveX = steerToward(target.x - me.position.x);
    if (best < 9.0f && me.isGrounded && bot.rng.nextBelow(getPersonaTraits(bot).hopOneInTicks) == 0) {
        f.buttons |= kButtonJump;
    }
}

void thinkHeist(ecs::World& w, BotBrain& bot, const BotView& me, InputFrame& f, BotIntent& intent) {
    const HeistState& h = ecs::getSingleton<HeistState>(w);
    const Vec2 ball = w.get<physics::Pose>(h.ball)->position;
    // Any goal pays the last toucher, so push the crown towards the nearer one.
    const f32 side = ball.x > 0.5f ? 1.0f : (ball.x < -0.5f ? -1.0f : (bot.player % 2 == 0 ? 1.0f : -1.0f));
    const f32 behind = ball.x - side * 1.4f; // where to stand to push it goal-wards
    const bool isWrongSide = (me.position.x - ball.x) * side > 0.0f;
    if (isWrongSide) {
        f.moveX = steerToward(behind - me.position.x);
        if (std::fabs(me.position.x - ball.x) < 2.0f && me.isGrounded) {
            f.buttons |= kButtonJump; // hop over the ball to get behind it
        }
    } else {
        f.moveX = steerToward(ball.x + side * 0.5f - me.position.x);
    }
    if (ball.y > me.position.y + 1.5f && std::fabs(ball.x - me.position.x) < 2.5f && me.isGrounded) {
        f.buttons |= kButtonJump;
    }
    intent.wantsRise = ball.y > me.position.y + 1.5f && std::fabs(ball.x - me.position.x) < 4.0f;
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (c.player != bot.player && w.isAlive(c.rig)) {
            intent.rivalDistance =
                std::min(intent.rivalDistance, length(w.get<physics::Pose>(c.rig)->position - me.position));
        }
    });
}

} // namespace nuts_bolts::game
