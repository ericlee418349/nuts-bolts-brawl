#pragma once

#include <array>
#include <memory>
#include <span>

#include "bench/bench.hpp"
#include "blueprint/blueprint.hpp"
#include "bot/bot.hpp"
#include "core/input_frame.hpp"
#include "core/rng.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "event/events.hpp"
#include "replay/highlights.hpp"
#include "replay/replay_components.hpp"
#include "rig/rig_components.hpp"
#include "tuning/tuning.hpp"

namespace prosthetic::game {

// The match (spec 1.2, 2.6 MatchFlow): a state machine over phases, each a row of
// {enter, tick, exit} function pointers. All match state is components of the match World:
// one MatchPlayer (+ BotBrain for bots) per seat and the MatchState / MatchStage singletons.
//
//   Lobby -> Build -> [Countdown -> Play -> Outro -> Results -> Build(rebuild)] x rounds -> Final
//
// Build phases hold a BuildBench, event phases an event Arena (MatchStage). After each event
// the best moments play back four at once and everyone votes (Highlights); the market and
// awards (M5) slot in as more phases.

enum class MatchPhase : u8 { Lobby, Build, Countdown, Play, Outro, Highlights, Results, Final, Count };

inline constexpr u32 kMaxRounds = kEventCount;
inline constexpr u32 kDefaultRounds = 3; // events per match; the order draws them from all kEventCount
inline constexpr f32 kResultsSeconds = 6.0f;
inline constexpr f32 kFinalSeconds = 12.0f;

struct MatchPlayer {
    Blueprint design; // carries damage and pick-ups between events (spec 1.7)
    InputFrame last;  // previous frame, for presses
    f32 budget;
    u16 score;
    u8 player;
    u8 human;  // a person plays this seat; otherwise it has a BotBrain
    u8 joined; // lobby
    u8 ready;  // build: done building
};

struct RoundResult {
    EventId id;
    Ranking ranking;
    std::array<u16, kMaxContestants> gains{};                   // points by player
    std::array<std::array<char, 24>, kMaxContestants> detail{}; // HUD line by player
    std::array<u16, kMaxContestants> votes{};                   // highlight votes received, by player
};

// Spec 1.4: three categories, one vote each, never for your own moment.
enum class VoteCategory : u8 { Funniest, Coolest, Saddest, Count };
inline constexpr u32 kVoteCategories = static_cast<u32>(VoteCategory::Count);
inline constexpr u8 kNoVote = 0xFF;  // not cast yet
inline constexpr u8 kAbstain = 0xFE; // nothing to vote for, or the time ran out

// Singleton: the highlight clips of the event just played and the votes on them.
struct VoteState {
    ClipPick pick;
    u8 category; // the one being voted on (kVoteCategories: revealing the results)
    f32 timer;   // seconds left in this category or in the reveal
    f32 time;    // seconds since the clips started (drives playback)
    f32 categoryTime;
    std::array<u8, kMaxContestants> cursor{}; // clip each voter is pointing at
    std::array<std::array<u8, kVoteCategories>, kMaxContestants> cast{};
    std::array<f32, kMaxContestants> botDelay{}; // when each bot makes up its mind
    std::array<std::array<u8, kVoteCategories>, kMaxClips> tally{};
    Pcg32 rng{1, 7};
};

struct MatchState {
    MatchPhase phase;
    MatchPhase next; // set by a tick to change phase
    u8 round;        // index of the current (or last finished) event
    u8 rounds;
    u8 rushApplied;
    u8 loop;     // bots-only attract mode: start over after the final standings
    u8 botsOnly; // skip the lobby: every seat is a bot
    BotKind botKind;
    f32 timer;
    u64 seed;
    std::array<EventId, kMaxRounds> order;
    std::array<RoundResult, kMaxRounds> results;
    u64 hash; // mixed from every event's final state, for determinism checks
};

// Moments worth announcing (knockouts, finishes, goals), copied out of the arena's per-tick
// GameEvents so the view sees every one even when a frame runs several ticks.
struct Announcement {
    GameEventType type;
    u8 player;
    u8 other;
    u32 serial; // 1, 2, 3, ... in the order they happened
};
struct MatchFeed {
    std::array<Announcement, 16> items{}; // ring buffer indexed by serial
    u32 serial = 0;                       // serial of the newest item
};

// Owns whichever world the current phase plays in.
struct MatchStage {
    std::unique_ptr<BuildBench> bench;
    std::unique_ptr<Arena> arena;
    std::array<std::unique_ptr<InputLog>, kMaxRounds> logs; // each finished event's input log
};

struct MatchSettings {
    Tuning tuning;
    u32 players;
};

struct MatchOptions {
    u32 players = 4;
    u64 seed = 1;
    bool botsOnly = false; // no lobby, every seat a bot
    bool loop = false;     // with botsOnly: play match after match
    u32 rounds = kDefaultRounds;
    BotKind bots = BotKind::Utility;
};

enum class MatchFlowPhase : u8 { Think, Flow, Count };

// Think: bots' frames for this tick (written into MatchFrames).
void botFramesSystem(ecs::World& w, const ecs::TickContext& ctx);
// Flow: runs the current phase's tick and any phase change it asks for.
void matchFlowSystem(ecs::World& w, const ecs::TickContext& ctx);

// Singleton: this tick's frame per seat: people's from the devices, bots' from botFramesSystem.
struct MatchFrames {
    std::array<InputFrame, kMaxContestants> frames{};
};

struct MatchFlow {
    ecs::World world;
    ecs::Scheduler scheduler;
    u64 tick = 0;

    MatchFlow(const Tuning& tuning, const MatchOptions& options);
    MatchFlow(const MatchFlow&) = delete;
    MatchFlow& operator=(const MatchFlow&) = delete;

    // One 60 Hz tick with the devices' frames (seats without a person ignore theirs).
    void step(std::span<const InputFrame> inputs);

    MatchState& state();
    MatchStage& stage();
    MatchPlayer& player(u32 seat);
    u32 players() const { return players_; }
    // Seats in standing order (score, then seat).
    std::array<u8, kMaxContestants> standings();

private:
    u32 players_ = 0;
    std::array<ecs::Entity, kMaxContestants> seats_{};
};

struct MatchSummary {
    std::array<u16, kMaxContestants> scores{};
    std::array<EventId, kMaxRounds> order{};
    u32 rounds = 0;
    u64 hash = 0;
    u64 ticks = 0;
    std::array<std::unique_ptr<InputLog>, kMaxRounds> logs; // one per event played
    u32 votes = 0;                                          // highlight votes cast in the whole match
    std::array<std::array<u16, kMaxContestants>, kMaxRounds> scoreAfter{}; // standings after each round
};

// Plays a whole bots-only match on the given tuning and seed, without a window.
MatchSummary runHeadlessMatch(const Tuning& tuning, u64 seed, BotKind bots = BotKind::Utility);

const char* phaseName(MatchPhase phase);

} // namespace prosthetic::game
