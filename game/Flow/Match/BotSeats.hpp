#pragma once

#include "Blueprint/Blueprint.hpp"
#include "Bot/BotDesign.hpp"
#include "Match/MatchComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

// The seats the computers play: what they build.

// Which hand a bot seat was dealt: its starter design and its design pool (CreateBotDesign). Dealt
// from a shuffle of the match seed, so no seat always gets the same (weakest) designs.
u32 GetBotDeal(const MatchState& s, u8 player);

// What a bot builds for round `round` on its budget and coupon.
BotDesign CreateSeatBotDesign(const MatchState& s, const MatchPlayer& mp, u32 round, f32 budget,
                              const Coupon& coupon, const Tuning& t);

} // namespace nuts_bolts::game
