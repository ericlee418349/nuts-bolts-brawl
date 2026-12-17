#include "bot/bot.hpp"

#include <algorithm>

#include "bot/bot_think.hpp"
#include "core/rng.hpp"
#include "ecs/singleton.hpp"
#include "ecs/world.hpp"
#include "event/event_components.hpp"
#include "event/events.hpp"
#include "physics/physics_systems.hpp"
#include "rig/rig_components.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 kCowardRetreat = 0.2f; // seconds of running off after a hard hit

InputFrame thinkMasher(BotBrain& bot, f32 dt) {
    bot.moveTime -= dt;
    if (bot.moveTime <= 0.0f) {
        bot.moveTime = bot.rng.nextInRange(0.2f, 0.6f);
        InputFrame f{};
        constexpr i8 kMoves[3] = {static_cast<i8>(-kAxisMax), 0, kAxisMax};
        f.moveX = kMoves[bot.rng.nextBelow(3)];
        for (int k = 0; k < kActionButtonCount; ++k) {
            if (bot.rng.nextBelow(2) == 0) {
                f.buttons |= getActionButton(k);
            }
        }
        if (bot.rng.nextBelow(5) == 0) {
            f.buttons |= kButtonJump;
        }
        bot.heldFrame = f;
    }
    return bot.heldFrame;
}

InputFrame thinkUtility(ecs::World& w, BotBrain& bot, f32 dt) {
    const Contestant* c = findContestant(w, bot.player);
    if (c == nullptr || getContestClock(w).isStarted == 0) {
        return InputFrame{};
    }
    if (!w.isAlive(c->rig)) {
        return bot.type == BotType::Masher ? thinkMasher(bot, dt) : thinkGhost(w, bot);
    }
    if (bot.type == BotType::Masher) {
        return thinkMasher(bot, dt);
    }
    const b2BodyId body = w.get<physics::RigidBody>(c->rig)->id;
    const Rig& rig = *w.get<Rig>(c->rig);
    const BotView me{w.get<physics::Pose>(c->rig)->position, physics::toVec2(b2Body_GetLinearVelocity(body)),
                     rig.isGrounded != 0};
    // A coward runs off for a moment after each new hard hit.
    bot.retreatSeconds = std::max(0.0f, bot.retreatSeconds - dt);
    if (rig.lastHitTick != bot.lastHitTick) {
        bot.lastHitTick = rig.lastHitTick;
        if (bot.persona == Persona::Coward) {
            bot.retreatSeconds = kCowardRetreat;
        }
    }
    InputFrame f{};
    BotIntent intent;
    f32 halfWidth = 0.0f; // the platform's half width, where there is an edge to fall off
    switch (getContestClock(w).contest) {
    case ContestType::Bridge:
        thinkBridge(w, me, f, intent);
        break;
    case ContestType::Ring:
        halfWidth = ecs::getSingleton<RingState>(w).halfWidth;
        thinkPush(w, bot, me, f, halfWidth, intent);
        dodgeSweeper(w, bot, me, f, halfWidth);
        break;
    case ContestType::Sumo:
        halfWidth = ecs::getSingleton<SumoState>(w).halfWidth;
        thinkPush(w, bot, me, f, halfWidth, intent);
        break;
    case ContestType::Heist:
        thinkHeist(w, bot, me, f, intent);
        break;
    case ContestType::Hill:
        thinkHill(w, me, f, intent);
        break;
    case ContestType::Count:
        break;
    }
    unstickBot(bot, me, f, dt, halfWidth);
    useParts(w, c->rig, bot, intent, f, dt);
    useClaws(w, c->rig, bot, me, f, halfWidth, dt);
    return f;
}

constexpr f32 kSloppyReact = 0.25f;   // seconds between looks at the arena
constexpr u32 kSloppyMissOneIn = 5;   // drops every action key on one look in this many
constexpr u32 kSloppyWrongOneIn = 10; // steers the wrong way on one look in this many

// A newcomer: decides like Utility, but late and with fumbles, then holds that frame.
InputFrame thinkSloppy(ecs::World& w, BotBrain& bot, f32 dt) {
    bot.moveTime -= dt;
    if (bot.moveTime > 0.0f) {
        return bot.heldFrame;
    }
    bot.moveTime += kSloppyReact;
    InputFrame f = thinkUtility(w, bot, kSloppyReact); // its timers advance by the time it was away
    if (bot.rng.nextBelow(kSloppyMissOneIn) == 0) {
        f.buttons = static_cast<u8>(f.buttons & kButtonJump);
    }
    if (bot.rng.nextBelow(kSloppyWrongOneIn) == 0) {
        f.moveX = static_cast<i8>(-f.moveX);
    }
    bot.heldFrame = f;
    return f;
}

} // namespace

Persona getSeatPersona(u8 seat) {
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

BotBrain makeBot(BotType type, u8 player, u64 seed) {
    return BotBrain{type, player, 0, Pcg32(seed, 0xb07u + player), 0.0f, 0.0f, 0.0f, InputFrame{}};
}

InputFrame thinkBot(ecs::World& w, BotBrain& bot, f32 dt) {
    return bot.type == BotType::Sloppy ? thinkSloppy(w, bot, dt) : thinkUtility(w, bot, dt);
}

} // namespace nuts_bolts::game
