#pragma once

#include <array>
#include <memory>
#include <optional>

#include "Arena/Arena.hpp"
#include "Arena/ContestArena.hpp"
#include "Bench/BuildBench.hpp"
#include "Blueprint/Blueprint.hpp"
#include "Bot/BotBrain.hpp"
#include "Bot/BotDesign.hpp"
#include "Contest/ContestComponents.hpp"
#include "Core/InputFrame.hpp"
#include "Match/DesignNote.hpp"
#include "Replay/ReplayComponents.hpp"
#include "Tuning/Tuning.hpp"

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

inline constexpr u32 MAX_ROUNDS = CONTEST_COUNT;
inline constexpr u32 DEFAULT_ROUNDS = 3; // contests per match; the order draws them from all CONTEST_COUNT
inline constexpr f32 RESULTS_SECONDS = 6.0f;
inline constexpr f32 FINAL_SECONDS = 12.0f;

inline constexpr u8 HUMAN_SEAT = 0; // 1P's seat: the keyboard and mouse drive it; 2P-4P use gamepads

struct MatchPlayer {
    Blueprint design;     // carries damage and pick-ups between contests (spec 1.7)
    InputFrame lastFrame; // previous frame, for presses
    f32 budget;
    u16 score;
    u8 player;
    u8 isHuman;                        // a person plays this seat; otherwise it has a BotBrain
    u8 isReady;                        // build: done building
    u8 choiceIndex = 0;                // brief: the option the person points at
    PartType coupon = PartType::Count; // market pick for the next build (ComputeCouponDiscount)
    PoolUse poolUse{};                 // bots: times each design-pool option was built (CreateBotDesign)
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
    std::array<u16, MAX_CONTESTANTS> gains{};                   // points by player
    std::array<std::array<char, 24>, MAX_CONTESTANTS> detail{}; // HUD line by player
    std::array<f32, MAX_CONTESTANTS> budget{};                  // build: each seat's budget
    std::array<f32, MAX_CONTESTANTS> spent{};                   // build: what its design cost
    std::array<DesignNote, MAX_CONTESTANTS> notes{};            // what each seat's design did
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
    std::array<ContestType, MAX_ROUNDS> order;
    std::array<RoundResult, MAX_ROUNDS> results;
    u64 hash; // mixed from every contest's final state, for determinism checks
};

// Owns whichever world the current phase plays in.
struct MatchStage {
    std::unique_ptr<BuildBench> bench;
    std::unique_ptr<Arena> arena;
    std::array<std::unique_ptr<InputLog>, MAX_ROUNDS> logs; // each finished contest's input log
};

struct MatchSettings {
    Tuning tuning;
    u32 playerCount;
    // Numbers saved during a match: they take over when the next round's build starts, so no
    // round mixes two tunings (its contest, its scoring and its replay share one).
    std::optional<Tuning> pendingTuning;
};

// Singleton: this tick's frame per seat: people's from the devices, bots' from WriteBotFramesSystem.
struct MatchFrames {
    std::array<InputFrame, MAX_CONTESTANTS> frames{};
};

} // namespace nuts_bolts::game
