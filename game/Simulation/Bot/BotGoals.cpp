#include "Bot/BotThink.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "Bot/BotBrain.hpp"
#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigComponents.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 PUSHER_HOP_NEAR = 0.6f; // bridge: jump when a pusher is this far ahead...
constexpr f32 PUSHER_HOP_FAR = 2.4f;  // ...up to this far
constexpr f32 BOULDER_BRACE = 3.5f;   // hill: hold on when a boulder rolling down is this close...
constexpr f32 BOULDER_HOP = 1.8f;     // ...and hop it from this close (without suction feet)
constexpr f32 BRACE_NEAR = 2.0f;      // a rival this close near the edge: stick the suction feet down

} // namespace

void ThinkBridge(ecs::World& w, const BotView& me, InputFrame& f, BotIntent& intent) {
    f.moveX = AXIS_MAX;
    intent.wantsRush = true;
    for (const auto& gap : BRIDGE_GAPS) {
        if (me.position.x > gap[0] - 2.4f && me.position.x < gap[0] - 0.4f && me.isGrounded) {
            f.buttons |= ButtonJump; // hop the gap
        }
        // Up to and over a gap, lift as well as push on.
        intent.wantsRise = intent.wantsRise || (me.position.x > gap[0] - 2.4f && me.position.x < gap[1]);
    }
    // Hop a pusher just ahead instead of walking into it until it shoves the rig back.
    w.Query<KinematicPath, physics::Pose>().Each(
        [&](ecs::Entity, const KinematicPath& path, const physics::Pose& p) {
            const f32 ahead = p.position.x - me.position.x;
            if (path.type == PathType::Pusher && ahead > PUSHER_HOP_NEAR && ahead < PUSHER_HOP_FAR &&
                me.isGrounded) {
                f.buttons |= ButtonJump;
            }
        });
}

// Hill: up the slopes, lifting while on one; a boulder rolling down at the rig is held out
// against with suction feet, or hopped.
void ThinkHill(ecs::World& w, const BotView& me, InputFrame& f, BotIntent& intent) {
    f.moveX = AXIS_MAX;
    intent.wantsRush = true;
    intent.wantsRise = me.position.x > HILL_SLOPES.front().x - 1.0f && me.position.x < HILL_SLOPES.back().x;
    w.Query<Boulder, physics::Pose>().Each([&](ecs::Entity, const Boulder&, const physics::Pose& p) {
        const f32 ahead = p.position.x - me.position.x;
        if (ahead < -0.5f || ahead > BOULDER_BRACE || p.position.y < me.position.y - 1.0f) {
            return;
        }
        intent.wantsBrace = true;
        if (ahead < BOULDER_HOP && me.isGrounded) {
            f.buttons |= ButtonJump;
        }
    });
}

// Ring: steps out from under the sweeper. Its low end passes near the middle of the platform;
// if that end will be within reach of the rig in the next half second, hop it when it is about
// to arrive, else walk away from it, unless away is over the edge of a platform of this halfWidth:
// then it stands its ground and hops the arm instead.
void DodgeSweeper(ecs::World& w, const BotBrain& bot, const BotView& me, InputFrame& f, f32 halfWidth) {
    const RingTuning& r = ecs::GetSingleton<ActiveTuning>(w).value.levels.ring;
    const f32 speed = GetSweepSpeed(r, GetContestClock(w).time);
    w.Query<KinematicPath, physics::Pose>().Each(
        [&](ecs::Entity, const KinematicPath& path, const physics::Pose& p) {
            if (path.type != PathType::Sweeper) {
                return;
            }
            constexpr std::array<f32, 4> LOOK_AHEAD_SECONDS{0.0f, 0.15f, 0.3f, 0.5f}; // seconds ahead
            for (const f32 ahead : LOOK_AHEAD_SECONDS) {
                const f32 a = p.angle + speed * ahead;
                const Vec2 arm{std::cos(a) * r.sweeperHalfLength, std::sin(a) * r.sweeperHalfLength};
                const Vec2 low = arm.y < 0.0f ? path.anchor + arm : path.anchor - arm; // the lower end
                if (low.y > me.position.y + 1.6f || std::fabs(low.x - me.position.x) > 1.4f) {
                    continue;
                }
                const f32 away = me.position.x >= low.x ? 1.0f : -1.0f;
                const bool isAwayOffPlatform =
                    away * me.position.x > halfWidth - ComputePersonaEdgeMargin(bot, halfWidth);
                if (ahead <= 0.15f && me.isGrounded) {
                    f.buttons |= ButtonJump;
                } else if (!isAwayOffPlatform) {
                    f.moveX = SteerToward(me.position.x - low.x, 0.0f); // away from where it will sweep
                }
                return;
            }
        });
}

// Ring and sumo: push the nearest rival, back off the edge of a platform of this halfWidth.
void ThinkPush(ecs::World& w, BotBrain& bot, const BotView& me, InputFrame& f, f32 halfWidth,
               BotIntent& intent) {
    // Nearest standing rival; a prankster goes for the person instead when they are not much
    // further (within 1.5 times the distance).
    f32 best = 1e9f;
    Vec2 target = Vec2{0.0f, 0.0f};
    f32 person = 1e9f;
    Vec2 personAt = Vec2{0.0f, 0.0f};
    w.Query<Contestant>().Each([&](ecs::Entity, const Contestant& c) {
        if (c.player == bot.player || !w.IsAlive(c.rig)) {
            return;
        }
        const Vec2 p = w.Get<physics::Pose>(c.rig)->position;
        const f32 d = LengthSq(p - me.position);
        if (d < best) {
            best = d;
            target = p;
        }
        if (c.player == PERSON_SEAT) {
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
        std::fabs(me.position.x) > halfWidth - 2.0f * ComputePersonaEdgeMargin(bot, halfWidth) &&
        intent.rivalDistance < BRACE_NEAR &&
        (target.x - me.position.x) * me.position.x < 0.0f; // the rival is on the inside, pushing out
    if (std::fabs(me.position.x) > halfWidth - ComputePersonaEdgeMargin(bot, halfWidth)) {
        f.moveX = SteerToward(-me.position.x); // back from the edge first
        return;
    }
    if (bot.retreatSeconds > 0.0f) {
        // A coward that was just hit runs from whoever is nearest, towards the middle.
        const f32 away = me.position.x >= target.x ? 1.0f : -1.0f;
        const bool isAwayOffPlatform =
            away * me.position.x > halfWidth - 2.0f * ComputePersonaEdgeMargin(bot, halfWidth);
        f.moveX = SteerToward(isAwayOffPlatform ? -me.position.x : away * 3.0f);
        intent.rivalDistance = 1e9f; // and does not swing while it runs
        return;
    }
    f.moveX = SteerToward(target.x - me.position.x);
    if (best < 9.0f && me.isGrounded && bot.rng.NextBelow(GetPersonaTraits(bot).hopOneInTicks) == 0) {
        f.buttons |= ButtonJump;
    }
}

void ThinkHeist(ecs::World& w, BotBrain& bot, const BotView& me, InputFrame& f, BotIntent& intent) {
    const HeistState& h = ecs::GetSingleton<HeistState>(w);
    const Vec2 ball = w.Get<physics::Pose>(h.ball)->position;
    // Any goal pays the last toucher, so push the crown towards the nearer one.
    const f32 side = ball.x > 0.5f ? 1.0f : (ball.x < -0.5f ? -1.0f : (bot.player % 2 == 0 ? 1.0f : -1.0f));
    const f32 behind = ball.x - side * 1.4f; // where to stand to push it goal-wards
    const bool isWrongSide = (me.position.x - ball.x) * side > 0.0f;
    if (isWrongSide) {
        f.moveX = SteerToward(behind - me.position.x);
        if (std::fabs(me.position.x - ball.x) < 2.0f && me.isGrounded) {
            f.buttons |= ButtonJump; // hop over the ball to get behind it
        }
    } else {
        f.moveX = SteerToward(ball.x + side * 0.5f - me.position.x);
    }
    if (ball.y > me.position.y + 1.5f && std::fabs(ball.x - me.position.x) < 2.5f && me.isGrounded) {
        f.buttons |= ButtonJump;
    }
    intent.wantsRise = ball.y > me.position.y + 1.5f && std::fabs(ball.x - me.position.x) < 4.0f;
    w.Query<Contestant>().Each([&](ecs::Entity, const Contestant& c) {
        if (c.player != bot.player && w.IsAlive(c.rig)) {
            intent.rivalDistance =
                std::min(intent.rivalDistance, Length(w.Get<physics::Pose>(c.rig)->position - me.position));
        }
    });
}

} // namespace nuts_bolts::game
