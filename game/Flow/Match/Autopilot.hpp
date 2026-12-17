#pragma once

#include "Bot/BotBrain.hpp"
#include "Core/InputFrame.hpp"
#include "Core/Types.hpp"

#include "Match/MatchFlow.hpp"
#include <array>
#include <vector>

namespace nuts_bolts::game {

// Plays every person's seat by itself, for demo recordings (--demo). It stays on each screen
// long enough to read it: on the contest card it points at another template before taking the
// first; on the first bench it picks an empty socket, adds the cheapest common part, glances at
// the second tray tab and test-drives the rig; in the contests it drives like a bot. The market
// and the screens after a contest move on by their own timers. With several people each one gets
// the whole contest card and bench routine in turn, as the shared screen passes to them.
//
// Data plus a free function, like BotBrain and ThinkBot: the brain of an input source that
// also clicks the screens.
struct Autopilot {
    u64 seed = 1;
    MatchPhase phase = MatchPhase::Count;
    u8 screenSeat = HUMAN_SEAT;   // the seat at the screen when time started
    f32 screenSeconds = 0.0f;     // seconds on the current screen
    u8 isFinished = 0;            // the match was played through: its final standings closed
    std::vector<BotBrain> brains; // one per seat (people's seats use theirs), remade every contest
};

Autopilot MakeAutopilot(u64 seed);
// Queues this tick's clicks on m and returns every seat's frame for the tick (only the seats
// people play mean anything).
std::array<InputFrame, MAX_CONTESTANTS> ThinkAutopilot(Autopilot& pilot, MatchFlow& m, f32 dt);

} // namespace nuts_bolts::game
