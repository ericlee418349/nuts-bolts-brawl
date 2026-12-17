#pragma once

#include <array>

#include "Bench/BuildBench.hpp"

namespace nuts_bolts::game {

// A click (or a shortcut key) on the person's screen. MatchFlow::command queues it and the
// phase handles it on the next tick, between ticks like the device input.
enum class MatchCommandType : u8 {
    Bench,    // an edit on the person's bench (Build)
    Choose,   // arg: the brief option to point at (Brief)
    Ready,    // start from the chosen option (Brief); done building, or not after all (Build)
    Buy,      // arg: the market offer to take (Market, on the person's turn)
    Pass,     // let the market turn go (Market, on the person's turn)
    Continue, // show every award at once, then move on (Awards); leave the final standings (Final);
              // skip the highlight (Highlight)
    Join,     // the next bot seat becomes a person's (Brief of the first round only)
};

struct MatchCommand {
    MatchCommandType type;
    u8 arg = 0;
    BenchCommand bench{};
};

// Singleton: the commands for this tick.
struct MatchCommands {
    std::array<MatchCommand, 8> items{};
    u32 count = 0;
};

} // namespace nuts_bolts::game
