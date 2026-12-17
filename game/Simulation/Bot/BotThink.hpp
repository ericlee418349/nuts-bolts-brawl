#pragma once

#include <cmath>

#include "Bot/BotBrain.hpp"
#include "Core/InputFrame.hpp"
#include "Core/Math.hpp"
#include "Core/Types.hpp"
#include "Ecs/World.hpp"

namespace nuts_bolts::game {

// The steps of a Utility bot's tick, for the bot module alone (BotBrain.cpp runs them in order): the
// contest's goal sets where to go and the intent, then the parts and claws serve it.

struct PersonaTraits {
    f32 edgeMarginScale;  // times the edge margin
    f32 strikeReachScale; // times the strike reach
    u32 hopOneInTicks;    // near a rival, hops on one tick in this many
};
const PersonaTraits& GetPersonaTraits(const BotBrain& bot);

inline constexpr u8 PERSON_SEAT = 0;     // the seat the person plays (Match/MatchFlow.hpp HUMAN_SEAT)
inline constexpr f32 EDGE_MARGIN = 1.2f; // ring and sumo: closer than this to the edge, head back in
inline constexpr f32 EDGE_SHARE = 0.3f;  // ...or this share of the half width, on a small platform
inline constexpr f32 STUCK_JUMP = 0.8f;  // stuck this long: jump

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

inline i8 SteerToward(f32 dx, f32 deadZone = 0.3f) {
    return dx > deadZone ? AXIS_MAX : (dx < -deadZone ? static_cast<i8>(-AXIS_MAX) : i8{0});
}
inline f32 Length(Vec2 v) {
    return std::sqrt(LengthSq(v));
}

// BotGoals.cpp: one per contest (the ring adds DodgeSweeper to ThinkPush).
void ThinkBridge(ecs::World& w, const BotView& me, InputFrame& f, BotIntent& intent);
void ThinkHill(ecs::World& w, const BotView& me, InputFrame& f, BotIntent& intent);
void DodgeSweeper(ecs::World& w, const BotBrain& bot, const BotView& me, InputFrame& f, f32 halfWidth);
void ThinkPush(ecs::World& w, BotBrain& bot, const BotView& me, InputFrame& f, f32 halfWidth,
               BotIntent& intent);
void ThinkHeist(ecs::World& w, BotBrain& bot, const BotView& me, InputFrame& f, BotIntent& intent);
// BotGhost.cpp: out of the contest, or waiting to respawn.
InputFrame ThinkGhost(ecs::World& w, BotBrain& bot);

// BotMove.cpp
// How close to the edge of a platform of this halfWidth this bot lets itself get.
f32 ComputePersonaEdgeMargin(const BotBrain& bot, f32 halfWidth);
// Jumps when it has not moved the way it is steering for a while, and backs up if that fails.
// On a platform (halfWidth > 0), never backs up over the edge it is near.
void UnstickBot(BotBrain& bot, const BotView& me, InputFrame& f, f32 dt, f32 halfWidth);

// BotParts.cpp
// Presses each action key whose parts help now: wheels the way it steers, thrusters and
// balloons along the intent, and strikers in pulses while a rival is in reach (or to shake loose).
void UseParts(ecs::World& w, ecs::Entity rig, BotBrain& bot, const BotIntent& intent, InputFrame& f, f32 dt);
// BotClaws.cpp
// Closes the claws on a rival in reach (or the crown), carries a rival to the edge and lets
// go there, carries the crown to the goal; opens again on anything else.
void UseClaws(ecs::World& w, ecs::Entity rig, BotBrain& bot, const BotView& me, InputFrame& f, f32 halfWidth,
              f32 dt);

} // namespace nuts_bolts::game
