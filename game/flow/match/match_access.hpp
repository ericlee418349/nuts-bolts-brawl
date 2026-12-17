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

const Tuning& getMatchTuning(ecs::World& w);
MatchState& getMatchState(ecs::World& w);
MatchStage& getMatchStage(ecs::World& w);

template <class Fn>
void forEachSeat(ecs::World& w, Fn&& fn) {
    w.query<MatchPlayer>().each([&](ecs::Entity, MatchPlayer& mp) { fn(mp); });
}
// nullptr if nobody sits there.
MatchPlayer* findPlayer(ecs::World& w, u8 player);

// The commands queued for this tick, from the person's screen.
std::span<const MatchCommand> getCommands(ecs::World& w);

// The person whose turn it is at the screen (brief, build), or nullptr in a bots-only match.
MatchPlayer* findHumanSeat(ecs::World& w);
// A bit per seat a person plays.
u8 getPeopleMask(ecs::World& w);
// The next person's seat after `after` (wrapping) that is not ready, or kNoPlayer.
u8 findNextPerson(ecs::World& w, u8 after, bool shouldSkipReady);

// What the seats press in an arena this tick: nothing while nobody may move yet, else the
// people's devices and the bots' MatchFrames. getSeatFrames cuts the array to the seats in play.
std::array<InputFrame, kMaxContestants> createNeutralFrames();
std::array<InputFrame, kMaxContestants> createPlayFrames(ecs::World& w, const ecs::TickContext& ctx);
std::span<const InputFrame> getSeatFrames(ecs::World& w,
                                          const std::array<InputFrame, kMaxContestants>& frames);

} // namespace nuts_bolts::game
