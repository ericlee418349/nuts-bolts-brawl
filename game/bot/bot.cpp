#include "bot/bot.hpp"

#include <box2d/box2d.h>

#include <algorithm>
#include <array>
#include <cmath>

#include "core/fixed_vector.hpp"
#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "event/ghosts.hpp"
#include "parts/part_catalog.hpp"
#include "physics/physics_components.hpp"
#include "rig/rig_components.hpp"

namespace prosthetic::game {

namespace {

constexpr f32 kPulseOn = 0.25f;     // strike keys: held this long...
constexpr f32 kPulseEvery = 0.6f;   // ...once per this many seconds (a glove fires on the press)
constexpr f32 kStrikeReach = 2.4f;  // a rival this close is worth swinging at
constexpr f32 kPushAlong = 0.5f;    // a thruster helps when it pushes this much along the wish
constexpr f32 kPushAgainst = -0.3f; // ...and hurts when it pushes this much against it
constexpr f32 kStuckJump = 0.8f;    // stuck this long: jump
constexpr f32 kStuckReverse = 2.2f; // stuck this long: back up
constexpr f32 kReverseFor = 0.6f;
constexpr f32 kEdgeMargin = 1.2f;    // ring and sumo: closer than this to the edge, head back in
constexpr f32 kEdgeShare = 0.3f;     // ...or this share of the half width, on a small platform
constexpr f32 kPusherHopNear = 0.6f; // bridge: jump when a pusher is this far ahead...
constexpr f32 kPusherHopFar = 2.4f;  // ...up to this far
constexpr f32 kBoulderBrace = 3.5f;  // hill: hold on when a boulder rolling down is this close...
constexpr f32 kBoulderHop = 1.8f;    // ...and hop it from this close (without suction feet)

struct PersonaTraits {
    f32 edge;   // times the edge margin
    f32 reach;  // times the strike reach
    u32 hopOne; // near a rival, hops on one tick in this many
};
constexpr std::array<PersonaTraits, kPersonaCount> kTraits{{
    {1.0f, 1.0f, 30},  // None
    {0.92f, 1.3f, 15}, // Brute
    {1.0f, 1.0f, 30},  // Coward
    {1.0f, 1.15f, 30}, // Prankster
}};
constexpr f32 kCowardRetreat = 0.2f; // seconds of running off after a hard hit
constexpr u8 kPersonSeat = 0;        // the seat the person plays (match/match.hpp kHumanSeat)

const PersonaTraits& traits(const BotBrain& bot) {
    return kTraits[static_cast<u32>(bot.persona)];
}

i8 steer(f32 dx, f32 deadZone = 0.3f) {
    return dx > deadZone ? kAxisMax : (dx < -deadZone ? static_cast<i8>(-kAxisMax) : i8{0});
}

struct BotView {
    Vec2 pos;
    Vec2 vel;
    bool grounded = false;
};

f32 length(Vec2 v) {
    return std::sqrt(lengthSq(v));
}

// What the event logic wants this tick; the action keys are chosen to serve it.
constexpr f32 kMagnetNear = 1.2f; // a rival closer than this is already in reach
constexpr f32 kMagnetFar = 3.4f;  // and one further than this is out of the magnet's reach
constexpr f32 kBraceNear = 2.0f;  // a rival this close near the edge: stick the suction feet down

struct Wish {
    bool rise = false;    // a gap or the crown is ahead and up
    bool rush = false;    // a race: speed always helps
    f32 rivalDist = 1e9f; // to the nearest standing rival rig
    bool brace = false;   // near the edge with a rival close: hold on to the floor
};

// What holding one action key does with the rig's parts as they are now (broken parts gone).
struct KeyUse {
    f32 roll = 0.0f; // wheels: > 0 rolls right, < 0 left (a motor turning clockwise rolls right)
    Vec2 push{};     // thrusters and balloons: summed direction they pull the rig
    u8 strike = 0;   // gloves, arms, pistons, horns: hit whatever is close
    u8 pull = 0;     // magnets: drag a rival in
    u8 stick = 0;    // suction feet: hold on (this key does nothing else when only stick is set)
    // Joints this key swings both ways at once (one leg forward, the other back): a gait key.
    // Pressed with its partner it cancels out, so it is pressed in turn with the others.
    u8 swingUp = 0;
    u8 swingDown = 0;
    bool gait() const { return swingUp != 0 && swingDown != 0; }
    bool onlySticks() const {
        return stick != 0 && roll == 0.0f && push.x == 0.0f && push.y == 0.0f && strike == 0 && pull == 0;
    }
};

std::array<KeyUse, kActionButtonCount> keyUses(ecs::World& w, ecs::Entity rig) {
    std::array<KeyUse, kActionButtonCount> uses{};
    const RigDesign* design = w.get<RigDesign>(rig);
    if (design == nullptr) {
        return uses;
    }
    w.query<RigPart, physics::Pose>().each([&](ecs::Entity, const RigPart& p, const physics::Pose& pose) {
        if (p.owner != rig || p.node < 0) {
            return;
        }
        const PartNode& node = design->blueprint.nodes[static_cast<u32>(p.node)];
        const Vec2 forward{std::cos(pose.angle), std::sin(pose.angle)};
        for (u32 k = 0; k < kActionButtonCount; ++k) {
            const f32 sign = static_cast<f32>(node.bind[k]);
            if (sign == 0.0f) {
                continue;
            }
            KeyUse& use = uses[k];
            switch (partGeometry(p.type).drive) {
            case DriveKind::Spin:
                use.roll += sign;
                break;
            case DriveKind::Thrust: // the flame points along +x, so the rig goes the other way
                use.push = use.push - forward;
                break;
            case DriveKind::Buoyant: // venting pulls the way the balloon points
                use.push = use.push + forward;
                break;
            case DriveKind::Servo:
                (sign > 0.0f ? use.swingUp : use.swingDown) = 1;
                use.strike = 1;
                break;
            case DriveKind::Piston:
            case DriveKind::Punch:
            case DriveKind::Honk:
                use.strike = 1;
                break;
            case DriveKind::Magnet:
                use.pull = 1;
                break;
            case DriveKind::Suction:
                use.stick = 1;
                break;
            case DriveKind::Grab: // a toggle that can pin the rig to a wall: left alone
            case DriveKind::None:
                break;
            }
        }
    });
    return uses;
}

// Presses each action key whose parts help now: wheels the way it steers, thrusters and
// balloons along the wish, and strikers in pulses while a rival is in reach (or to shake loose).
// ---- Claws ----
//
// A claw toggles shut on each fresh press of its key and welds to the first thing it touches
// that is not its own rig (the floor too). The bot only works keys that drive claws and
// nothing else, so working them never fires anything by surprise.

constexpr f32 kClawReach = 1.6f;  // closes when a target is this near the claw
constexpr f32 kClawEmpty = 0.3f;  // shut on nothing this long: open again
constexpr f32 kClawCarry = 1.5f;  // carrying a rival this long: let go wherever it is
constexpr f32 kCrownLetGo = 3.0f; // lets the crown go this far short of the goal line
constexpr f32 kThrowSpeed = 5.0f; // lets a held rival go when it moves outwards this fast (m/s)

enum class Held : u8 { Nothing, Rival, Crown, Other };

struct ClawView {
    u8 key = 0xff; // claw-only action key, or 0xff
    Vec2 at{};     // where the first claw on it is
    bool closed = false;
    Held held = Held::Nothing;
    Vec2 heldAt{};         // where what it holds is
    Vec2 heldVel{};        // and how fast it is moving
    bool anchored = false; // a claw holds the floor or debris: the rig is pinned in place
};

Held heldBy(ecs::World& w, const Grip& g, u8 me, Vec2& at, Vec2& vel) {
    if (B2_IS_NULL(g.joint) || !b2Joint_IsValid(g.joint)) {
        return Held::Nothing;
    }
    const ecs::Entity e = physics::entityOf(b2Joint_GetBodyB(g.joint));
    if (!w.alive(e)) {
        return Held::Other;
    }
    if (const physics::Pose* pose = w.get<physics::Pose>(e)) {
        at = pose->position;
    }
    vel = physics::toVec2(b2Body_GetLinearVelocity(b2Joint_GetBodyB(g.joint)));
    if (w.has<Ball>(e)) {
        return Held::Crown;
    }
    ecs::Entity owner = e;
    if (const RigPart* part = w.get<RigPart>(e)) {
        owner = part->owner;
    }
    const Rig* rig = w.alive(owner) ? w.get<Rig>(owner) : nullptr;
    return rig != nullptr && rig->player != me && !w.has<Debris>(e) ? Held::Rival : Held::Other;
}

ClawView lookAtClaws(ecs::World& w, ecs::Entity rig, u8 me) {
    ClawView view;
    const RigDesign* design = w.get<RigDesign>(rig);
    if (design == nullptr) {
        return view;
    }
    // Which keys drive a claw, and which drive anything else.
    std::array<u8, kActionButtonCount> claws{};
    std::array<u8, kActionButtonCount> others{};
    w.query<RigPart>().each([&](ecs::Entity, const RigPart& p) {
        if (p.owner != rig || p.node < 0) {
            return;
        }
        const PartNode& node = design->blueprint.nodes[static_cast<u32>(p.node)];
        for (u32 k = 0; k < kActionButtonCount; ++k) {
            if (node.bind[k] != 0) {
                ++(p.type == PartType::Claw ? claws[k] : others[k]);
            }
        }
    });
    for (u32 k = 0; k < kActionButtonCount && view.key == 0xff; ++k) {
        if (claws[k] != 0 && others[k] == 0) {
            view.key = static_cast<u8>(k);
        }
    }
    if (view.key == 0xff) {
        return view;
    }
    bool first = true;
    w.query<RigPart, Grip, physics::Pose>().each(
        [&](ecs::Entity, const RigPart& p, const Grip& g, const physics::Pose& pose) {
            if (p.owner != rig || p.node < 0 ||
                design->blueprint.nodes[static_cast<u32>(p.node)].bind[view.key] == 0) {
                return;
            }
            if (first) {
                first = false;
                view.at = pose.position;
                view.closed = g.closed != 0;
            }
            Vec2 at{};
            Vec2 vel{};
            const Held h = heldBy(w, g, me, at, vel);
            view.anchored = view.anchored || h == Held::Other;
            if (h != Held::Nothing && (view.held == Held::Nothing || h != Held::Other)) {
                view.held = h;
                view.heldAt = at;
                view.heldVel = vel;
            }
        });
    return view;
}

// Closes the claws on a rival in reach (or the crown), carries a rival to the edge and lets
// go there, carries the crown to the goal; opens again on anything else.
void useClaws(ecs::World& w, ecs::Entity rig, BotBrain& bot, const BotView& me, InputFrame& f, f32 half,
              f32 dt) {
    const ClawView claw = lookAtClaws(w, rig, bot.player);
    if (claw.key == 0xff) {
        return;
    }
    const EventId id = eventClock(w).id;
    const bool fight = id == EventId::Ring || id == EventId::Sumo;
    const bool heist = id == EventId::Heist;
    bot.clawTime += dt;
    bool toggle = false;
    if (!claw.closed) {
        // Open: close on a rival within reach (fights) or the crown (heist).
        Vec2 target{1e9f, 1e9f};
        if (fight) {
            w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
                if (c.player != bot.player && w.alive(c.rig)) {
                    const Vec2 p = w.get<physics::Pose>(c.rig)->position;
                    if (lengthSq(p - claw.at) < lengthSq(target - claw.at)) {
                        target = p;
                    }
                }
            });
        }
        toggle = lengthSq(target - claw.at) < kClawReach * kClawReach;
    } else if (claw.anchored) {
        // One claw on the rival and the other on the floor pins the rig where it stands: let go.
        toggle = true;
    } else if (claw.held == Held::Rival && fight) {
        // Drag them to the edge on their side, and let go mid-swing when the arms are flinging
        // them outwards (a throw), or at the edge.
        const f32 side = claw.heldAt.x >= me.pos.x ? 1.0f : -1.0f;
        f.moveX = steer(side * half - me.pos.x);
        const f32 outwards = claw.heldVel.x * (claw.heldAt.x >= 0.0f ? 1.0f : -1.0f);
        if (outwards > kThrowSpeed && bot.clawTime > 0.25f) {
            toggle = true;
        }
        toggle = toggle ||
                 std::fabs(claw.heldAt.x) > half - 0.5f * std::min(kEdgeMargin, kEdgeShare * half) ||
                 bot.clawTime > kClawCarry;
    } else if (claw.held == Held::Crown && heist) {
        const f32 line = ecs::singleton<ActiveTuning>(w).value.levels.heist.goalLine;
        const f32 side = claw.heldAt.x >= 0.0f ? 1.0f : -1.0f;
        f.moveX = steer(side * line - me.pos.x);
        toggle = std::fabs(claw.heldAt.x) > line - kCrownLetGo || bot.clawTime > 2.0f * kClawCarry;
    } else {
        // Shut on nothing for a moment, or on the floor, debris or the wrong thing: open.
        toggle = claw.held != Held::Nothing || bot.clawTime > kClawEmpty;
    }
    if (toggle && bot.clawKeyDown == 0) {
        f.buttons |= actionButton(static_cast<int>(claw.key));
        bot.clawKeyDown = 1;
        bot.clawTime = 0.0f;
    } else {
        f.buttons = static_cast<u8>(f.buttons & ~actionButton(static_cast<int>(claw.key)));
        bot.clawKeyDown = 0;
    }
}

void useParts(ecs::World& w, ecs::Entity rig, BotBrain& bot, const Wish& wish, InputFrame& f, f32 dt) {
    bot.actionTime += dt;
    if (bot.actionTime >= kPulseEvery) {
        bot.actionTime -= kPulseEvery;
    }
    const bool pulse = bot.actionTime < kPulseOn;
    const f32 dirX = f.moveX > 0 ? 1.0f : (f.moveX < 0 ? -1.0f : 0.0f);
    Vec2 want{dirX, wish.rise ? 1.0f : 0.0f};
    const f32 wantLen = length(want);
    const bool pushWanted =
        wantLen > 0.0f && (wish.rush || wish.rise || wish.rivalDist < 2.0f * kStrikeReach);
    if (wantLen > 0.0f) {
        want = want * (1.0f / wantLen);
    }
    const bool stuck = bot.stuckTime > kStuckJump;
    const auto uses = keyUses(w, rig);
    // Walking: the gait keys take turns, one per half pulse, so the legs swing back and forth
    // instead of holding still against each other.
    const bool walking = dirX != 0.0f && wish.rivalDist >= kStrikeReach;
    const u32 step = bot.actionTime < kPulseEvery * 0.5f ? 0u : 1u;
    u32 gaitIndex = 0;
    for (u32 k = 0; k < kActionButtonCount; ++k) {
        const KeyUse& use = uses[k];
        if (use.gait()) {
            if (walking && gaitIndex % 2u == step) {
                f.buttons |= actionButton(static_cast<int>(k));
            }
            ++gaitIndex;
            if (walking) {
                continue;
            }
        }
        f32 score = 0.0f;
        if (use.roll != 0.0f && dirX != 0.0f) {
            score += use.roll * dirX > 0.0f ? 1.0f : -1.0f;
        }
        const f32 pushLen = length(use.push);
        if (pushLen > 0.0f && pushWanted) {
            const f32 along = dot(use.push, want) / pushLen;
            score += along > kPushAlong ? 1.0f : (along < kPushAgainst ? -1.0f : 0.0f);
        }
        if (use.strike != 0 && pulse && (wish.rivalDist < kStrikeReach * traits(bot).reach || stuck)) {
            score += 1.0f;
        }
        if (use.pull != 0 && wish.rivalDist > kMagnetNear && wish.rivalDist < kMagnetFar) {
            score += 1.0f; // drag them into reach of everything else
        }
        if (use.onlySticks()) {
            score = wish.brace ? 1.0f : -1.0f;
        }
        if (score > 0.0f) {
            f.buttons |= actionButton(static_cast<int>(k));
        }
    }
}

// How close to the edge of a platform half wide a bot lets itself get. A fixed 1.2 m on a
// shrunk 3 m ring left only the middle to fight in, and bots shoved to a standstill there.
f32 edgeMargin(f32 half) {
    return std::min(kEdgeMargin, kEdgeShare * half);
}

f32 marginFor(const BotBrain& bot, f32 half) {
    return edgeMargin(half) * traits(bot).edge;
}

// Jumps when it has not moved the way it is steering for a while, and backs up if that fails.
// On a platform half wide (half > 0), never backs up over the edge it is near.
void unstick(BotBrain& bot, const BotView& me, InputFrame& f, f32 dt, f32 half) {
    const bool nearEdge = half > 0.0f && std::fabs(me.pos.x) > half - marginFor(bot, half);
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

void thinkBridge(ecs::World& w, const BotView& me, InputFrame& f, Wish& wish) {
    f.moveX = kAxisMax;
    wish.rush = true;
    for (const auto& gap : kBridgeGaps) {
        if (me.pos.x > gap[0] - 2.4f && me.pos.x < gap[0] - 0.4f && me.grounded) {
            f.buttons |= kButtonJump; // hop the gap
        }
        // Up to and over a gap, lift as well as push on.
        wish.rise = wish.rise || (me.pos.x > gap[0] - 2.4f && me.pos.x < gap[1]);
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

// Hill: up the slopes, lifting while on one; a boulder rolling down at the rig is held out
// against with suction feet, or hopped.
void thinkHill(ecs::World& w, const BotView& me, InputFrame& f, Wish& wish) {
    f.moveX = kAxisMax;
    wish.rush = true;
    wish.rise = me.pos.x > kHillSlopes.front().x - 1.0f && me.pos.x < kHillSlopes.back().x;
    w.query<Boulder, physics::Pose>().each([&](ecs::Entity, const Boulder&, const physics::Pose& p) {
        const f32 ahead = p.position.x - me.pos.x;
        if (ahead < -0.5f || ahead > kBoulderBrace || p.position.y < me.pos.y - 1.0f) {
            return;
        }
        wish.brace = true;
        if (ahead < kBoulderHop && me.grounded) {
            f.buttons |= kButtonJump;
        }
    });
}

// Ring: steps out from under the sweeper. Its low end passes near the middle of the platform;
// if that end will be within reach of the rig in the next half second, hop it when it is about
// to arrive, else walk away from it, unless away is over the edge of a platform half wide:
// then it stands its ground and hops the arm instead.
void dodgeSweeper(ecs::World& w, const BotBrain& bot, const BotView& me, InputFrame& f, f32 half) {
    const RingTuning& r = ecs::singleton<ActiveTuning>(w).value.levels.ring;
    const f32 speed = sweepSpeed(r, eventClock(w).time);
    w.query<KinematicPath, physics::Pose>().each(
        [&](ecs::Entity, const KinematicPath& path, const physics::Pose& p) {
            if (path.kind != PathKind::Sweeper) {
                return;
            }
            constexpr std::array<f32, 4> kLook{0.0f, 0.15f, 0.3f, 0.5f}; // seconds ahead
            for (const f32 ahead : kLook) {
                const f32 a = p.angle + speed * ahead;
                const Vec2 arm{std::cos(a) * r.sweeperHalfLength, std::sin(a) * r.sweeperHalfLength};
                const Vec2 low = arm.y < 0.0f ? path.anchor + arm : path.anchor - arm; // the lower end
                if (low.y > me.pos.y + 1.6f || std::fabs(low.x - me.pos.x) > 1.4f) {
                    continue;
                }
                const f32 away = me.pos.x >= low.x ? 1.0f : -1.0f;
                const bool awayIsOff = away * me.pos.x > half - marginFor(bot, half);
                if (ahead <= 0.15f && me.grounded) {
                    f.buttons |= kButtonJump;
                } else if (!awayIsOff) {
                    f.moveX = steer(me.pos.x - low.x, 0.0f); // away from where it will sweep
                }
                return;
            }
        });
}

// Ring and sumo: push the nearest rival, back off the edge of a platform half wide.
void thinkPush(ecs::World& w, BotBrain& bot, const BotView& me, InputFrame& f, f32 half, Wish& wish) {
    // Nearest standing rival; a prankster goes for the person instead when they are not much
    // further (within 1.5 times the distance).
    f32 best = 1e9f;
    Vec2 target = Vec2{0.0f, 0.0f};
    f32 person = 1e9f;
    Vec2 personAt = Vec2{0.0f, 0.0f};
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
        if (c.player == kPersonSeat) {
            person = d;
            personAt = p;
        }
    });
    if (bot.persona == Persona::Prankster && person < 2.25f * best) {
        best = person;
        target = personAt;
    }
    wish.rivalDist = std::sqrt(best);
    wish.brace = std::fabs(me.pos.x) > half - 2.0f * marginFor(bot, half) && wish.rivalDist < kBraceNear &&
                 (target.x - me.pos.x) * me.pos.x < 0.0f; // the rival is on the inside, pushing out
    if (std::fabs(me.pos.x) > half - marginFor(bot, half)) {
        f.moveX = steer(-me.pos.x); // back from the edge first
        return;
    }
    if (bot.retreat > 0.0f) {
        // A coward that was just hit runs from whoever is nearest, towards the middle.
        const f32 away = me.pos.x >= target.x ? 1.0f : -1.0f;
        const bool awayIsOff = away * me.pos.x > half - 2.0f * marginFor(bot, half);
        f.moveX = steer(awayIsOff ? -me.pos.x : away * 3.0f);
        wish.rivalDist = 1e9f; // and does not swing while it runs
        return;
    }
    f.moveX = steer(target.x - me.pos.x);
    if (best < 9.0f && me.grounded && bot.rng.nextBelow(traits(bot).hopOne) == 0) {
        f.buttons |= kButtonJump;
    }
}

void thinkHeist(ecs::World& w, BotBrain& bot, const BotView& me, InputFrame& f, Wish& wish) {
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
    wish.rise = ball.y > me.pos.y + 1.5f && std::fabs(ball.x - me.pos.x) < 4.0f;
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (c.player != bot.player && w.alive(c.rig)) {
            wish.rivalDist = std::min(wish.rivalDist, length(w.get<physics::Pose>(c.rig)->position - me.pos));
        }
    });
}

// A bot ghost floats over a rival and drops whenever it is above them. Rivals are ranked by
// lead (furthest on the bridge, else nearest the middle); each ghost takes a different rank (by
// its order among the ghosts), so three ghosts do not all chase the leader.
InputFrame thinkGhost(ecs::World& w, BotBrain& bot) {
    InputFrame f{};
    const Ghost* ghost = findGhost(w, bot.player);
    if (ghost == nullptr) {
        return f;
    }
    const bool bridge = isRace(eventClock(w).id);
    struct Rival {
        f32 lead;
        Vec2 pos;
    };
    FixedVector<Rival, kMaxContestants> rivals;
    w.query<Contestant>().each([&](ecs::Entity, const Contestant& c) {
        if (c.player == bot.player || !w.alive(c.rig) || rivals.full()) {
            return;
        }
        const Vec2 p = w.get<physics::Pose>(c.rig)->position;
        rivals.push_back(Rival{bridge ? p.x : -std::fabs(p.x), p});
    });
    if (rivals.empty()) {
        return f;
    }
    std::sort(rivals.begin(), rivals.end(), [](const Rival& a, const Rival& b) { return a.lead > b.lead; });
    // Rank among the ghosts, not the seat: with two rivals left, seats 1 and 3 would both take
    // rank 1 by seat, while ghost ranks 0 and 1 split them.
    u32 rank = 0;
    w.query<Ghost>().each([&](ecs::Entity, const Ghost& g) { rank += g.player < bot.player ? 1u : 0u; });
    Vec2 target = rivals[rank % rivals.size()].pos;
    if (bot.persona == Persona::Prankster) {
        if (const Contestant* person = findContestant(w, kPersonSeat);
            person != nullptr && w.alive(person->rig)) {
            target = w.get<physics::Pose>(person->rig)->position; // haunts the person, whoever leads
        }
    }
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

Persona seatPersona(u8 seat) {
    switch (seat) {
    case 1:
        return Persona::Brute;
    case 2:
        return Persona::Coward;
    case 3:
        return Persona::Prankster;
    default:
        return Persona::None;
    }
}

BotBrain makeBot(BotKind kind, u8 player, u64 seed) {
    return BotBrain{kind, player, 0, Pcg32(seed, 0xb07u + player), 0.0f, 0.0f, 0.0f, InputFrame{}};
}

namespace {

InputFrame thinkFor(ecs::World& w, BotBrain& bot, f32 dt) {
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
    const Rig& rig = *w.get<Rig>(c->rig);
    const BotView me{w.get<physics::Pose>(c->rig)->position, physics::toVec2(b2Body_GetLinearVelocity(body)),
                     rig.grounded != 0};
    // A coward runs off for a moment after each new hard hit.
    bot.retreat = std::max(0.0f, bot.retreat - dt);
    if (rig.lastHitTick != bot.lastHitTick) {
        bot.lastHitTick = rig.lastHitTick;
        if (bot.persona == Persona::Coward) {
            bot.retreat = kCowardRetreat;
        }
    }
    InputFrame f{};
    Wish wish;
    f32 half = 0.0f; // the platform's half width, where there is an edge to fall off
    switch (eventClock(w).id) {
    case EventId::Bridge:
        thinkBridge(w, me, f, wish);
        break;
    case EventId::Ring:
        half = ecs::singleton<RingState>(w).half;
        thinkPush(w, bot, me, f, half, wish);
        dodgeSweeper(w, bot, me, f, half);
        break;
    case EventId::Sumo:
        half = ecs::singleton<SumoState>(w).half;
        thinkPush(w, bot, me, f, half, wish);
        break;
    case EventId::Heist:
        thinkHeist(w, bot, me, f, wish);
        break;
    case EventId::Hill:
        thinkHill(w, me, f, wish);
        break;
    case EventId::Count:
        break;
    }
    unstick(bot, me, f, dt, half);
    useParts(w, c->rig, bot, wish, f, dt);
    useClaws(w, c->rig, bot, me, f, half, dt);
    return f;
}

constexpr f32 kSloppyReact = 0.25f;   // seconds between looks at the arena
constexpr u32 kSloppyMissOneIn = 5;   // drops every action key on one look in this many
constexpr u32 kSloppyWrongOneIn = 10; // steers the wrong way on one look in this many

// A newcomer: decides like Utility, but late and with fumbles, then holds that frame.
InputFrame thinkSloppy(ecs::World& w, BotBrain& bot, f32 dt) {
    bot.moveTime -= dt;
    if (bot.moveTime > 0.0f) {
        return bot.held;
    }
    bot.moveTime += kSloppyReact;
    InputFrame f = thinkFor(w, bot, kSloppyReact); // its timers advance by the time it was away
    if (bot.rng.nextBelow(kSloppyMissOneIn) == 0) {
        f.buttons = static_cast<u8>(f.buttons & kButtonJump);
    }
    if (bot.rng.nextBelow(kSloppyWrongOneIn) == 0) {
        f.moveX = static_cast<i8>(-f.moveX);
    }
    bot.held = f;
    return f;
}

} // namespace

InputFrame botThink(ecs::World& w, BotBrain& bot, f32 dt) {
    return bot.kind == BotKind::Sloppy ? thinkSloppy(w, bot, dt) : thinkFor(w, bot, dt);
}

} // namespace prosthetic::game
