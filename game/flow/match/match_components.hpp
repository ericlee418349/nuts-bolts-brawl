#pragma once

#include <array>
#include <memory>
#include <optional>

#include "arena/arena.hpp"
#include "arena/event_arena.hpp"
#include "bench/bench.hpp"
#include "blueprint/blueprint.hpp"
#include "bot/bot.hpp"
#include "bot/bot_design.hpp"
#include "core/input_frame.hpp"
#include "event/event_components.hpp"
#include "match/design_note.hpp"
#include "replay/replay_components.hpp"
#include "tuning/tuning.hpp"

namespace nuts_bolts::game {

// Components and singletons of the match World.

enum class MatchPhase : u8 {
    Lobby,
    Brief,
    Build,
    Countdown,
    Play,
    Outro,
    Highlight, // the round's best moment again, in slow motion (skipped in bots-only matches)
    Results,
    Market,
    Awards,
    Final,
    Count
};

inline constexpr u32 kMaxRounds = kContestCount;
inline constexpr u32 kDefaultRounds = 3; // contests per match; the order draws them from all kContestCount
inline constexpr f32 kResultsSeconds = 6.0f;
inline constexpr f32 kFinalSeconds = 12.0f;

inline constexpr u8 kHumanSeat = 0; // 1P's seat: the keyboard and mouse drive it; 2P-4P use gamepads

struct MatchPlayer {
    Blueprint design;     // carries damage and pick-ups between contests (spec 1.7)
    InputFrame lastFrame; // previous frame, for presses
    f32 budget;
    u16 score;
    u8 player;
    u8 isHuman;                        // a person plays this seat; otherwise it has a BotBrain
    u8 isReady;                        // build: done building
    u8 choiceIndex = 0;                // brief: the option the person points at
    PartType coupon = PartType::Count; // market pick for the next build (computeCouponDiscount)
    PoolUse poolUse{};                 // bots: times each design-pool option was built (createBotDesign)
    // Running counts for the awards.
    u16 breaks = 0;
    u16 falls = 0;
    u16 knockouts = 0;
    u16 ghostDrops = 0;
    f32 longestAir = 0.0f;
    PartTally tally{}; // this contest only
};

struct RoundResult {
    ContestType contest;
    Ranking ranking;
    std::array<u16, kMaxContestants> gains{};                   // points by player
    std::array<std::array<char, 24>, kMaxContestants> detail{}; // HUD line by player
    std::array<f32, kMaxContestants> budget{};                  // build: each seat's budget
    std::array<f32, kMaxContestants> spent{};                   // build: what its design cost
    std::array<DesignNote, kMaxContestants> notes{};            // what each seat's design did
};

struct MatchState {
    MatchPhase phase;
    MatchPhase nextPhase; // set by a tick to change phase
    u8 round;             // index of the current (or last finished) contest
    u8 rounds;
    u8 isLooping;   // bots-only attract mode: start over after the final standings
    u8 isBotsOnly;  // every seat is a bot
    u8 peopleCount; // seats 0 .. people-1 are played by people (0 in a bots-only match)
    u8 screenSeat;  // brief and build: the seat whose turn it is at the shared screen
    BotType botType;
    f32 timer;
    u64 seed;
    std::array<ContestType, kMaxRounds> order;
    std::array<RoundResult, kMaxRounds> results;
    u64 hash; // mixed from every contest's final state, for determinism checks
};

// Owns whichever world the current phase plays in.
struct MatchStage {
    std::unique_ptr<BuildBench> bench;
    std::unique_ptr<Arena> arena;
    std::array<std::unique_ptr<InputLog>, kMaxRounds> logs; // each finished contest's input log
};

struct MatchSettings {
    Tuning tuning;
    u32 playerCount;
    // Numbers saved during a match: they take over when the next round's build starts, so no
    // round mixes two tunings (its contest, its scoring and its replay share one).
    std::optional<Tuning> pendingTuning;
};

// Singleton: this tick's frame per seat: people's from the devices, bots' from writeBotFramesSystem.
struct MatchFrames {
    std::array<InputFrame, kMaxContestants> frames{};
};

} // namespace nuts_bolts::game
