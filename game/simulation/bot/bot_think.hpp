#pragma once

#include <cmath>

#include "bot/bot.hpp"
#include "core/input_frame.hpp"
#include "core/math.hpp"
#include "core/types.hpp"
#include "ecs/world.hpp"

namespace nuts_bolts::game {

// The steps of a Utility bot's tick, for the bot module alone (bot.cpp runs them in order): the
// contest's goal sets where to go and the intent, then the parts and claws serve it.

struct PersonaTraits {
    f32 edgeMarginScale;  // times the edge margin
    f32 strikeReachScale; // times the strike reach
    u32 hopOneInTicks;    // near a rival, hops on one tick in this many
};
const PersonaTraits& getPersonaTraits(const BotBrain& bot);

inline constexpr u8 kPersonSeat = 0;     // the seat the person plays (match/match.hpp kHumanSeat)
inline constexpr f32 kEdgeMargin = 1.2f; // ring and sumo: closer than this to the edge, head back in
inline constexpr f32 kEdgeShare = 0.3f;  // ...or this share of the half width, on a small platform
inline constexpr f32 kStuckJump = 0.8f;  // stuck this long: jump

struct BotView {
    Vec2 position;
    Vec2 velocity;
    bool isGrounded = false;
};

// What the contest logic wants this tick; the action keys are chosen to serve it.
struct BotIntent {
    bool wantsRise = false;   // a gap or the crown is ahead and up
    bool wantsRush = false;   // a race: speed always helps
    f32 rivalDistance = 1e9f; // to the nearest standing rival rig
    bool wantsBrace = false;  // near the edge with a rival close: hold on to the floor
};

inline i8 steerToward(f32 dx, f32 deadZone = 0.3f) {
    return dx > deadZone ? kAxisMax : (dx < -deadZone ? static_cast<i8>(-kAxisMax) : i8{0});
}
inline f32 length(Vec2 v) {
    return std::sqrt(lengthSq(v));
}

// bot_goals.cpp: one per contest (the ring adds dodgeSweeper to thinkPush).
void thinkBridge(ecs::World& w, const BotView& me, InputFrame& f, BotIntent& intent);
void thinkHill(ecs::World& w, const BotView& me, InputFrame& f, BotIntent& intent);
void dodgeSweeper(ecs::World& w, const BotBrain& bot, const BotView& me, InputFrame& f, f32 halfWidth);
void thinkPush(ecs::World& w, BotBrain& bot, const BotView& me, InputFrame& f, f32 halfWidth,
               BotIntent& intent);
void thinkHeist(ecs::World& w, BotBrain& bot, const BotView& me, InputFrame& f, BotIntent& intent);
// bot_ghost.cpp: out of the contest, or waiting to respawn.
InputFrame thinkGhost(ecs::World& w, BotBrain& bot);

// bot_move.cpp
// How close to the edge of a platform of this halfWidth this bot lets itself get.
f32 computePersonaEdgeMargin(const BotBrain& bot, f32 halfWidth);
// Jumps when it has not moved the way it is steering for a while, and backs up if that fails.
// On a platform (halfWidth > 0), never backs up over the edge it is near.
void unstickBot(BotBrain& bot, const BotView& me, InputFrame& f, f32 dt, f32 halfWidth);

// bot_parts.cpp
// Presses each action key whose parts help now: wheels the way it steers, thrusters and
// balloons along the intent, and strikers in pulses while a rival is in reach (or to shake loose).
void useParts(ecs::World& w, ecs::Entity rig, BotBrain& bot, const BotIntent& intent, InputFrame& f, f32 dt);
// bot_claws.cpp
// Closes the claws on a rival in reach (or the crown), carries a rival to the edge and lets
// go there, carries the crown to the goal; opens again on anything else.
void useClaws(ecs::World& w, ecs::Entity rig, BotBrain& bot, const BotView& me, InputFrame& f, f32 halfWidth,
              f32 dt);

} // namespace nuts_bolts::game
