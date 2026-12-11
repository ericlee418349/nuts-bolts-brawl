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
class Autopilot {
public:
    explicit Autopilot(u64 seed) : seed_(seed), brain_(makeBot(BotKind::Utility, kHumanSeat, seed)) {}

    // Queues this tick's clicks on m and returns the person's frame for the tick.
    InputFrame step(MatchFlow& m, f32 dt);
    // The match was played through: its final standings closed.
    bool finished() const { return finished_; }

private:
    InputFrame brief(MatchFlow& m, f32 before) const;
    InputFrame build(MatchFlow& m, f32 before) const;

    u64 seed_;
    MatchPhase phase_ = MatchPhase::Count;
    f32 time_ = 0.0f; // seconds in the current phase
    bool finished_ = false;
    BotBrain brain_; // remade at the start of every event
};

} // namespace prosthetic::game
