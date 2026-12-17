#pragma once

#include <array>

#include "Contest/ContestComponents.hpp"

namespace nuts_bolts::game {

// Awards (spec 1.6): titles that favour the colourful losers, each worth awardPoints.
enum class AwardType : u8 { MostBroken, FrequentFlyer, BestSupporting, Poltergeist, Daredevil, Count };

inline constexpr u32 AWARD_TYPE_COUNT = static_cast<u32>(AwardType::Count);
inline constexpr std::array<const char*, AWARD_TYPE_COUNT> AWARD_NAMES{
    "MOST BROKEN", "FREQUENT FLYER", "BEST SUPPORTING", "POLTERGEIST", "DAREDEVIL"};
inline constexpr f32 AWARD_REVEAL_SECONDS = 1.8f; // per title
inline constexpr f32 AWARD_HOLD_SECONDS = 3.0f;   // after the last one

struct AwardStats {
    u16 breaks = 0, falls = 0, ghostDrops = 0, knockouts = 0, wins = 0;
    f32 longestAir = 0.0f;
};

struct Award {
    AwardType type;
    u8 player;
    f32 value; // what won it: parts, seconds, knockouts, drops or falls
};

struct AwardState {
    std::array<Award, AWARD_TYPE_COUNT> awards{};
    u8 count = 0;
    f32 time = 0.0f;
    f32 timer = 0.0f;
};

// One award per kind whose best value is above 0 (best supporting: the most knockouts among
// players who never won a contest). Ties go to the lower total score, then the lower seat.
AwardState ComputeAwards(const std::array<AwardStats, MAX_CONTESTANTS>& stats,
                         const std::array<u16, MAX_CONTESTANTS>& scores, u32 playerCount);

} // namespace nuts_bolts::game
