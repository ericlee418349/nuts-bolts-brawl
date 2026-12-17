#include "Bot/BotBrain.hpp"

#include <algorithm>

#include "Bot/BotThink.hpp"
#include "Contest/ContestComponents.hpp"
#include "Contest/ContestRules.hpp"
#include "Core/Rng.hpp"
#include "Ecs/Singleton.hpp"
#include "Ecs/World.hpp"
#include "Physics/PhysicsSystems.hpp"
#include "Rig/RigComponents.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 COWARD_RETREAT = 0.2f; // seconds of running off after a hard hit

InputFrame ThinkMasher(BotBrain& bot, f32 dt) {
    bot.moveTime -= dt;
    if (bot.moveTime <= 0.0f) {
        bot.moveTime = bot.rng.NextInRange(0.2f, 0.6f);
        InputFrame f{};
        constexpr i8 MOVES[3] = {static_cast<i8>(-AXIS_MAX), 0, AXIS_MAX};
        f.moveX = MOVES[bot.rng.NextBelow(3)];
        for (int k = 0; k < ACTION_BUTTON_COUNT; ++k) {
            if (bot.rng.NextBelow(2) == 0) {
                f.buttons |= GetActionButton(k);
            }
        }
        if (bot.rng.NextBelow(5) == 0) {
            f.buttons |= ButtonJump;
        }
        bot.heldFrame = f;
    }
    return bot.heldFrame;
}

InputFrame ThinkUtility(ecs::World& w, BotBrain& bot, f32 dt) {
    const Contestant* c = FindContestant(w, bot.player);
    if (c == nullptr || GetContestClock(w).isStarted == 0) {
        return InputFrame{};
    }
    if (!w.IsAlive(c->rig)) {
        return bot.type == BotType::Masher ? ThinkMasher(bot, dt) : ThinkGhost(w, bot);
    }
    if (bot.type == BotType::Masher) {
        return ThinkMasher(bot, dt);
    }
    const b2BodyId body = w.Get<physics::RigidBody>(c->rig)->id;
    const Rig& rig = *w.Get<Rig>(c->rig);
    const BotView me{w.Get<physics::Pose>(c->rig)->position, physics::ToVec2(b2Body_GetLinearVelocity(body)),
                     rig.isGrounded != 0};
    // A coward runs off for a moment after each new hard hit.
    bot.retreatSeconds = std::max(0.0f, bot.retreatSeconds - dt);
    if (rig.lastHitTick != bot.lastHitTick) {
        bot.lastHitTick = rig.lastHitTick;
        if (bot.persona == Persona::Coward) {
            bot.retreatSeconds = COWARD_RETREAT;
        }
    }
    InputFrame f{};
    BotIntent intent;
    f32 halfWidth = 0.0f; // the platform's half width, where there is an edge to fall off
    switch (GetContestClock(w).contest) {
    case ContestType::Bridge:
        ThinkBridge(w, me, f, intent);
        break;
    case ContestType::Ring:
        halfWidth = ecs::GetSingleton<RingState>(w).halfWidth;
        ThinkPush(w, bot, me, f, halfWidth, intent);
        DodgeSweeper(w, bot, me, f, halfWidth);
        break;
    case ContestType::Sumo:
        halfWidth = ecs::GetSingleton<SumoState>(w).halfWidth;
        ThinkPush(w, bot, me, f, halfWidth, intent);
        break;
    case ContestType::Heist:
        ThinkHeist(w, bot, me, f, intent);
        break;
    case ContestType::Hill:
        ThinkHill(w, me, f, intent);
        break;
    case ContestType::Count:
        break;
    }
    UnstickBot(bot, me, f, dt, halfWidth);
    UseParts(w, c->rig, bot, intent, f, dt);
    UseClaws(w, c->rig, bot, me, f, halfWidth, dt);
    return f;
}

constexpr f32 SLOPPY_REACT = 0.25f;     // seconds between looks at the arena
constexpr u32 SLOPPY_MISS_ONE_IN = 5;   // drops every action key on one look in this many
constexpr u32 SLOPPY_WRONG_ONE_IN = 10; // steers the wrong way on one look in this many

// A newcomer: decides like Utility, but late and with fumbles, then holds that frame.
InputFrame ThinkSloppy(ecs::World& w, BotBrain& bot, f32 dt) {
    bot.moveTime -= dt;
    if (bot.moveTime > 0.0f) {
        return bot.heldFrame;
    }
    bot.moveTime += SLOPPY_REACT;
    InputFrame f = ThinkUtility(w, bot, SLOPPY_REACT); // its timers advance by the time it was away
    if (bot.rng.NextBelow(SLOPPY_MISS_ONE_IN) == 0) {
        f.buttons = static_cast<u8>(f.buttons & ButtonJump);
    }
    if (bot.rng.NextBelow(SLOPPY_WRONG_ONE_IN) == 0) {
        f.moveX = static_cast<i8>(-f.moveX);
    }
    bot.heldFrame = f;
    return f;
}

} // namespace

Persona GetSeatPersona(u8 seat) {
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

BotBrain MakeBot(BotType type, u8 player, u64 seed) {
    return BotBrain{type, player, 0, Pcg32(seed, 0xb07u + player), 0.0f, 0.0f, 0.0f, InputFrame{}};
}

InputFrame ThinkBot(ecs::World& w, BotBrain& bot, f32 dt) {
    return bot.type == BotType::Sloppy ? ThinkSloppy(w, bot, dt) : ThinkUtility(w, bot, dt);
}

} // namespace nuts_bolts::game
