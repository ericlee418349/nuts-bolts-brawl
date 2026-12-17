#include "Bot/BotThink.hpp"

#include <algorithm>
#include <array>
#include <cmath>

#include "Bot/BotBrain.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 STUCK_REVERSE = 2.2f; // stuck this long: back up
constexpr f32 REVERSE_FOR = 0.6f;

constexpr std::array<PersonaTraits, PERSONA_COUNT> TRAITS{{
    {1.0f, 1.0f, 30},  // None
    {0.92f, 1.3f, 15}, // Brute
    {1.0f, 1.0f, 30},  // Coward
    {1.0f, 1.15f, 30}, // Prankster
}};

// How close to the edge of a platform of this halfWidth a bot lets itself get. A fixed 1.2 m on a
// shrunk 3 m ring left only the middle to fight in, and bots shoved to a standstill there.
f32 ComputeEdgeMargin(f32 halfWidth) {
    return std::min(EDGE_MARGIN, EDGE_SHARE * halfWidth);
}

} // namespace

const PersonaTraits& GetPersonaTraits(const BotBrain& bot) {
    return TRAITS[static_cast<u32>(bot.persona)];
}

f32 ComputePersonaEdgeMargin(const BotBrain& bot, f32 halfWidth) {
    return ComputeEdgeMargin(halfWidth) * GetPersonaTraits(bot).edgeMarginScale;
}

void UnstickBot(BotBrain& bot, const BotView& me, InputFrame& f, f32 dt, f32 halfWidth) {
    const bool isNearEdge =
        halfWidth > 0.0f && std::fabs(me.position.x) > halfWidth - ComputePersonaEdgeMargin(bot, halfWidth);
    const bool isReversingOutwards =
        isNearEdge && ((f.moveX > 0 && me.position.x < 0.0f) || (f.moveX < 0 && me.position.x > 0.0f));
    if (bot.isReversing != 0 && isReversingOutwards) {
        bot.isReversing = 0;
        bot.stuckTime = 0.0f;
    }
    if (bot.isReversing != 0) {
        bot.stuckTime -= dt;
        f.moveX = static_cast<i8>(-f.moveX);
        if (bot.stuckTime <= STUCK_REVERSE - REVERSE_FOR) {
            bot.isReversing = 0;
            bot.stuckTime = 0.0f;
        }
        return;
    }
    const bool isTrying = f.moveX != 0;
    const bool isMoving = (f.moveX > 0 && me.velocity.x > 0.6f) || (f.moveX < 0 && me.velocity.x < -0.6f);
    bot.stuckTime = isTrying && !isMoving ? bot.stuckTime + dt : 0.0f;
    if (bot.stuckTime > STUCK_JUMP && me.isGrounded) {
        f.buttons |= ButtonJump;
    }
    if (bot.stuckTime > STUCK_REVERSE && !isReversingOutwards) {
        bot.isReversing = 1;
    }
}

} // namespace nuts_bolts::game
