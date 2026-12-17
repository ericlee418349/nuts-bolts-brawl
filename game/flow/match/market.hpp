#pragma once

#include <array>

#include "blueprint/blueprint.hpp"
#include "event/event_components.hpp"

namespace nuts_bolts::game {

// Market (spec 1.6): one part type on offer per seat, at a discount; players pick one each, lowest
// total score first, until the offers run out.
inline constexpr u32 kMarketOffers = 4;          // one per seat: the leader still gets a pick
inline constexpr f32 kMarketCloseSeconds = 2.0f; // the picks stay on screen this long

struct MarketState {
    std::array<PartType, kMarketOffers> offers{};
    std::array<u8, kMarketOffers> takenBy{}; // kNoPlayer while still on offer
    std::array<u8, kMaxContestants> order{}; // seats in picking order
    u8 turnIndex = 0;                        // index into order; >= players when done
    u8 cursorIndex = 0;                      // offer the picking player points at
    f32 timer = 0.0f;                        // this pick, then the closing look
    f32 botDelay = 0.0f;
};

// Seats by total score, lowest first. Ties go round the table from firstSeat (the round number),
// so no seat always picks first.
std::array<u8, kMaxContestants> computeMarketOrder(const std::array<u16, kMaxContestants>& scores,
                                                   u32 playerCount, u32 firstSeat);

} // namespace nuts_bolts::game
