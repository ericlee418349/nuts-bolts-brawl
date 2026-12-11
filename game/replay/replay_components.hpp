#pragma once

#include <array>
#include <vector>

#include "core/input_frame.hpp"
#include "core/types.hpp"
#include "event/event_components.hpp"
#include "replay/snapshot.hpp"
#include "tuning/tuning.hpp"

namespace prosthetic::game {

// Replay components (spec 2.6). An event arena carries them as singletons; the Record
// phase systems fill them. Every arena registers them, so component ids never depend on
// whether an arena records.

inline constexpr u32 kNotStarted = ~0u;

// One tick of an event: every seat's input and the state hash after the tick.
struct TickRecord {
    std::array<InputFrame, kMaxContestants> frames{};
    u64 hash = 0;
};

// Layer 1: the input log. Setup + tuning + inputs replays the event exactly.
struct InputLog {
    EventSetup setup;
    Tuning tuning{};
    u32 playStart = kNotStarted; // first tick with the event started (startEvent before it)
    u8 truncated = 0;            // ran out of reserved ticks: the tail was not recorded
    std::vector<TickRecord> ticks;
};

} // namespace prosthetic::game
