#include "bot/bot_think.hpp"

#include <array>
#include <cmath>

#include "bot/bot.hpp"
#include "ecs/world.hpp"
#include "parts/part_catalog.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 kPulseOn = 0.25f;     // strike keys: held this long...
constexpr f32 kPulseEvery = 0.6f;   // ...once per this many seconds (a glove fires on the press)
constexpr f32 kStrikeReach = 2.4f;  // a rival this close is worth swinging at
constexpr f32 kPushAlong = 0.5f;    // a thruster helps when it pushes this much along the intent
constexpr f32 kPushAgainst = -0.3f; // ...and hurts when it pushes this much against it
// What the contest logic wants this tick; the action keys are chosen to serve it.
constexpr f32 kMagnetNear = 1.2f; // a rival closer than this is already in reach
constexpr f32 kMagnetFar = 3.4f;  // and one further than this is out of the magnet's reach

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
    bool isGait() const { return swingUp != 0 && swingDown != 0; }
    bool isOnlySticks() const {
        return stick != 0 && roll == 0.0f && push.x == 0.0f && push.y == 0.0f && strike == 0 && pull == 0;
    }
};

std::array<KeyUse, kActionButtonCount> getKeyUses(ecs::World& w, ecs::Entity rig) {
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
            switch (getPartGeometry(p.type).drive) {
            case DriveType::Spin:
                use.roll += sign;
                break;
            case DriveType::Thrust: // the flame points along +x, so the rig goes the other way
                use.push = use.push - forward;
                break;
            case DriveType::Buoyant: // venting pulls the way the balloon points
                use.push = use.push + forward;
                break;
            case DriveType::Servo:
                (sign > 0.0f ? use.swingUp : use.swingDown) = 1;
                use.strike = 1;
                break;
            case DriveType::Piston:
            case DriveType::Punch:
            case DriveType::Honk:
                use.strike = 1;
                break;
            case DriveType::Magnet:
                use.pull = 1;
                break;
            case DriveType::Suction:
                use.stick = 1;
                break;
            case DriveType::Grab: // a toggle that can pin the rig to a wall: left alone
            case DriveType::None:
                break;
            }
        }
    });
    return uses;
}

} // namespace

void useParts(ecs::World& w, ecs::Entity rig, BotBrain& bot, const BotIntent& intent, InputFrame& f, f32 dt) {
    bot.actionTime += dt;
    if (bot.actionTime >= kPulseEvery) {
        bot.actionTime -= kPulseEvery;
    }
    const bool isPulseOn = bot.actionTime < kPulseOn;
    const f32 dirX = f.moveX > 0 ? 1.0f : (f.moveX < 0 ? -1.0f : 0.0f);
    Vec2 want{dirX, intent.wantsRise ? 1.0f : 0.0f};
    const f32 wantLen = length(want);
    const bool wantsPush = wantLen > 0.0f && (intent.wantsRush || intent.wantsRise ||
                                              intent.rivalDistance < 2.0f * kStrikeReach);
    if (wantLen > 0.0f) {
        want = want * (1.0f / wantLen);
    }
    const bool isStuck = bot.stuckTime > kStuckJump;
    const auto uses = getKeyUses(w, rig);
    // Walking: the gait keys take turns, one per half pulse, so the legs swing back and forth
    // instead of holding still against each other.
    const bool isWalking = dirX != 0.0f && intent.rivalDistance >= kStrikeReach;
    const u32 step = bot.actionTime < kPulseEvery * 0.5f ? 0u : 1u;
    u32 gaitIndex = 0;
    for (u32 k = 0; k < kActionButtonCount; ++k) {
        const KeyUse& use = uses[k];
        if (use.isGait()) {
            if (isWalking && gaitIndex % 2u == step) {
                f.buttons |= getActionButton(static_cast<int>(k));
            }
            ++gaitIndex;
            if (isWalking) {
                continue;
            }
        }
        f32 score = 0.0f;
        if (use.roll != 0.0f && dirX != 0.0f) {
            score += use.roll * dirX > 0.0f ? 1.0f : -1.0f;
        }
        const f32 pushLen = length(use.push);
        if (pushLen > 0.0f && wantsPush) {
            const f32 along = dot(use.push, want) / pushLen;
            score += along > kPushAlong ? 1.0f : (along < kPushAgainst ? -1.0f : 0.0f);
        }
        if (use.strike != 0 && isPulseOn &&
            (intent.rivalDistance < kStrikeReach * getPersonaTraits(bot).strikeReachScale || isStuck)) {
            score += 1.0f;
        }
        if (use.pull != 0 && intent.rivalDistance > kMagnetNear && intent.rivalDistance < kMagnetFar) {
            score += 1.0f; // drag them into reach of everything else
        }
        if (use.isOnlySticks()) {
            score = intent.wantsBrace ? 1.0f : -1.0f;
        }
        if (score > 0.0f) {
            f.buttons |= getActionButton(static_cast<int>(k));
        }
    }
}

} // namespace nuts_bolts::game
