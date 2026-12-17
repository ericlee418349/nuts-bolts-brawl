#include "bot/bot_think.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "bot/bot.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 kStuckReverse = 2.2f; // stuck this long: back up
constexpr f32 kReverseFor = 0.6f;

constexpr std::array<PersonaTraits, kPersonaCount> kTraits{{
    {1.0f, 1.0f, 30},  // None
    {0.92f, 1.3f, 15}, // Brute
    {1.0f, 1.0f, 30},  // Coward
    {1.0f, 1.15f, 30}, // Prankster
}};

// How close to the edge of a platform half wide a bot lets itself get. A fixed 1.2 m on a
// shrunk 3 m ring left only the middle to fight in, and bots shoved to a standstill there.
f32 edgeMargin(f32 half) {
    return std::min(kEdgeMargin, kEdgeShare * half);
}

} // namespace

const PersonaTraits& personaTraits(const BotBrain& bot) {
    return kTraits[static_cast<u32>(bot.persona)];
}

f32 marginFor(const BotBrain& bot, f32 half) {
    return edgeMargin(half) * personaTraits(bot).edge;
}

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

} // namespace nuts_bolts::game
