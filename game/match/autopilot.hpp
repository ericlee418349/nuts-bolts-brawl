#pragma once

#include "bot/bot.hpp"
#include "core/input_frame.hpp"
#include "core/types.hpp"
#include "match/match.hpp"

namespace prosthetic::game {

// Plays the person's seat by itself, for demo recordings (--demo). It stays on each screen
// long enough to read it: on the event card it points at another template before taking the
// first; on the first bench it picks an empty socket, adds the cheapest common part, glances at
// the second tray tab and test-drives the rig; in the events it drives like a bot. The market
// and the screens after an event move on by their own timers.
//
// Data plus a free function, like BotBrain and botThink: the brain of an input source that
// also clicks the screens.
struct Autopilot {
    u64 seed = 1;
    MatchPhase phase = MatchPhase::Count;
    f32 time = 0.0f; // seconds in the current phase
    u8 finished = 0; // the match was played through: its final standings closed
    BotBrain brain = makeBot(BotKind::Utility, kHumanSeat, 1); // remade at the start of every event
};

Autopilot makeAutopilot(u64 seed);
// Queues this tick's clicks on m and returns the person's frame for the tick.
InputFrame autopilotThink(Autopilot& pilot, MatchFlow& m, f32 dt);

} // namespace prosthetic::game
