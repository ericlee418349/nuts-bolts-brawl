#pragma once

#include <array>
#include <span>

#include "core/input_frame.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "match/commands.hpp"
#include "match/match_components.hpp"

namespace nuts_bolts::game {

// Reading the match World, shared by the phases and the match's systems. Everyone else goes
// through MatchFlow (match/match.hpp).

const Tuning& matchTuning(ecs::World& w);
MatchState& matchState(ecs::World& w);
MatchStage& matchStage(ecs::World& w);

template <class Fn>
void forSeats(ecs::World& w, Fn&& fn) {
    w.query<MatchPlayer>().each([&](ecs::Entity, MatchPlayer& mp) { fn(mp); });
}
// nullptr if nobody sits there.
MatchPlayer* findPlayer(ecs::World& w, u8 player);

// The commands queued for this tick, from the person's screen.
std::span<const MatchCommand> commandsOf(ecs::World& w);

// The person whose turn it is at the screen (brief, build), or nullptr in a bots-only match.
MatchPlayer* humanSeat(ecs::World& w);
// A bit per seat a person plays.
u8 peopleMask(ecs::World& w);
// The next person's seat after `after` (wrapping) that is not ready, or kNoPlayer.
u8 nextPerson(ecs::World& w, u8 after, bool skipReady);

// What the seats press in an arena this tick: nothing while nobody may move yet, else the
// people's devices and the bots' MatchFrames. seatsOf cuts the array to the seats in play.
std::array<InputFrame, kMaxContestants> neutralFrames();
std::array<InputFrame, kMaxContestants> playFrames(ecs::World& w, const ecs::TickContext& ctx);
std::span<const InputFrame> seatsOf(ecs::World& w, const std::array<InputFrame, kMaxContestants>& frames);

} // namespace nuts_bolts::game
