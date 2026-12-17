#pragma once

#include <array>
#include <memory>
#include <span>

#include "Arena/ContestArena.hpp"
#include "Bot/BotBrain.hpp"
#include "Contest/ContestComponents.hpp"
#include "Core/InputFrame.hpp"
#include "Ecs/Scheduler.hpp"
#include "Match/Awards.hpp"
#include "Match/BriefOptions.hpp"
#include "Match/DesignNote.hpp"
#include "Match/HighlightReel.hpp"
#include "Match/Market.hpp"
#include "Match/MatchComponents.hpp"
#include "Match/MatchFeeds.hpp"
#include "Match/MatchRequests.hpp"
#include "Match/Standings.hpp"
#include "Replay/ReplayComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

// The match (spec 1.2, 2.6 MatchFlow): a state machine over phases, each a row of
// {enter, tick, exit} function pointers. All match state is components of the match World:
// one MatchPlayer (+ BotBrain for bots) per seat and the MatchState / MatchStage singletons.
//
//   Lobby -> Brief -> Build -> [Countdown -> Play -> Outro -> Results -> Market -> Brief -> Build]
//         x rounds (the last Results goes to Awards) -> Awards -> Final
//
// The brief shows the coming contest and lets the person start from a template (or keep last
// round's rig); the build then waits for them to say ready, however long it takes.
//
// One person plays seat HUMAN_SEAT against bots in the others (every seat is a bot in a
// bots-only match). Build phases hold a BuildBench, contest phases a contest Arena (MatchStage).
// Between contests the market sells four parts at a discount, trailing players first; titles
// are handed out last.
//
// Each phase has a file in Match/Phases/. This header brings in everything outside code needs;
// MatchAccess.hpp, MatchSystems.hpp, ArenaEventReaders.hpp and BotSeats.hpp are the flow's own.

struct MatchOptions {
    u32 playerCount = 4;
    u64 seed = 1;
    bool isBotsOnly = false; // every seat a bot (else people play seats 0 .. people-1)
    u32 peopleCount = 1;     // 1 to players: how many play on this machine (the rest are bots)
    bool isLooping = false;  // with isBotsOnly: play match after match
    u32 rounds = DEFAULT_ROUNDS;
    BotType bots = BotType::Utility;
};

enum class MatchFlowPhase : u8 { Think, Flow, Count };

struct MatchFlow {
    ecs::World world;
    ecs::Scheduler scheduler;
    u64 tick = 0;

    MatchFlow(const Tuning& tuning, const MatchOptions& options);
    MatchFlow(const MatchFlow&) = delete;
    MatchFlow& operator=(const MatchFlow&) = delete;

    // One tick with the devices' frames (seats without a person ignore theirs).
    void Step(std::span<const InputFrame> inputs);
    // New numbers from a saved tuning.json, used from the next round's build on.
    void Retune(const Tuning& tuning);
    // Adds a request from the person's screen for the next step (dropped past MAX_MATCH_REQUESTS).
    void PushRequest(const MatchRequest& request);

    MatchState& State();
    MatchStage& Stage();
    MatchPlayer& GetPlayer(u32 seat);
    u32 PlayerCount() const { return _players; }
    // How many seats people play, and the seat whose turn it is at the screen (brief, build).
    u32 PeopleCount();
    u8 ScreenSeat();
    // Final standings (ComputeFinalRanking of the scores so far).
    Ranking ComputeStandings();

private:
    u32 _players = 0;
    std::array<ecs::Entity, MAX_CONTESTANTS> _seats{};
};

struct MatchSummary {
    std::array<u16, MAX_CONTESTANTS> scores{};
    std::array<ContestType, MAX_ROUNDS> order{};
    u32 rounds = 0;
    u64 hash = 0;
    u64 ticks = 0;
    bool hasTimedOut = false; // stopped at the tick limit before reaching the final
    std::array<std::unique_ptr<InputLog>, MAX_ROUNDS> logs;                // one per contest played
    u32 placed = 0;                                                        // placement points handed out
    u32 awards = 0;                                                        // titles handed out
    std::array<Award, AWARD_TYPE_COUNT> titles{};                          // the first `awards` of them
    std::array<std::array<u16, MAX_CONTESTANTS>, MAX_ROUNDS> scoreAfter{}; // standings after each round
    std::array<std::array<f32, MAX_CONTESTANTS>, MAX_ROUNDS> budget{};     // each round's build budget
    std::array<std::array<f32, MAX_CONTESTANTS>, MAX_ROUNDS> spent{};      // and what the design cost
    std::array<u8, MAX_CONTESTANTS> pool{};                                // each bot's dealt design pool
};

// Plays a whole bots-only match on the given tuning and seed, without a window.
MatchSummary RunHeadlessMatch(const Tuning& tuning, u64 seed, BotType bots = BotType::Utility);

const char* GetPhaseName(MatchPhase phase);

} // namespace nuts_bolts::game
