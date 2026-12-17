#pragma once

#include <array>
#include <span>

#include "Core/FixedVector.hpp"
#include "Core/InputFrame.hpp"
#include "Ecs/Scheduler.hpp"
#include "Ecs/World.hpp"
#include "Match/MatchComponents.hpp"
#include "Match/MatchRequests.hpp"

namespace nuts_bolts::game {

// Reading the match World, shared by the phases and the match's systems. Everyone else goes
// through MatchFlow (Match/MatchFlow.hpp).

const Tuning& GetMatchTuning(ecs::World& w);
MatchState& GetMatchState(ecs::World& w);
MatchStage& GetMatchStage(ecs::World& w);

template <class Fn>
void ForEachSeat(ecs::World& w, Fn&& fn) {
    w.Query<MatchPlayer>().Each([&](ecs::Entity, MatchPlayer& mp) { fn(mp); });
}
// nullptr if nobody sits there.
MatchPlayer* FindPlayer(ecs::World& w, u8 player);

// This tick's requests from the person's screen, oldest first. A copy, so that handling one may
// spawn and destroy entities.
FixedVector<MatchRequest, MAX_MATCH_REQUESTS> GetRequests(ecs::World& w);

// The person whose turn it is at the screen (brief, build), or nullptr in a bots-only match.
MatchPlayer* FindHumanSeat(ecs::World& w);
// A bit per seat a person plays.
u8 GetPeopleMask(ecs::World& w);
// The next person's seat after `after` (wrapping) that is not ready, or NO_PLAYER.
u8 FindNextPerson(ecs::World& w, u8 after, bool shouldSkipReady);

// What the seats press in an arena this tick: nothing while nobody may move yet, else the
// people's devices and the bots' MatchFrames. GetSeatFrames cuts the array to the seats in play.
std::array<InputFrame, MAX_CONTESTANTS> CreateNeutralFrames();
std::array<InputFrame, MAX_CONTESTANTS> CreatePlayFrames(ecs::World& w, const ecs::TickContext& ctx);
std::span<const InputFrame> GetSeatFrames(ecs::World& w,
                                          const std::array<InputFrame, MAX_CONTESTANTS>& frames);

} // namespace nuts_bolts::game
