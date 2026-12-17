#pragma once

#include <array>
#include <vector>

#include "Contest/ContestComponents.hpp"
#include "Core/InputFrame.hpp"
#include "Core/Types.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

// Replay components (spec 2.6). A contest arena carries them as singletons; the Record
// phase systems fill them. Every arena registers them, so component ids never depend on
// whether an arena records.

inline constexpr u32 NOT_STARTED = ~0u;

// One tick of a contest: every seat's input and the state hash after the tick.
struct TickRecord {
    std::array<InputFrame, MAX_CONTESTANTS> frames{};
    u64 hash = 0;
};

// Layer 1: the input log. Setup + tuning + inputs replays the contest exactly.
struct InputLog {
    ContestSetup setup;
    Tuning tuning{};
    u32 playStart = NOT_STARTED; // first tick with the contest started (StartContest before it)
    u8 isTruncated = 0;          // ran out of reserved ticks: the tail was not recorded
    std::vector<TickRecord> ticks;
};

} // namespace nuts_bolts::game
