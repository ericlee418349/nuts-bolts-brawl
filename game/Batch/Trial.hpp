#pragma once

#include <array>
#include <span>
#include <string>

#include "Blueprint/Blueprint.hpp"
#include "Bot/BotBrain.hpp"
#include "Contest/ContestRules.hpp"
#include "Replay/ReplayComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

// One simulated contest for the batch simulator (spec 3.2): four seats, each with a design and
// a bot, run headless to the end (or a time limit) while the metrics of spec 3.4 are
// counted. Independent of everything else, so trials run in parallel, one World each.

enum class TrialSuite : u8 { Archetypes, Floor, Random, Skill, Count };
inline constexpr std::array<const char*, static_cast<u32>(TrialSuite::Count)> SUITE_NAMES{
    "archetypes", "floor", "random", "skill"};
inline constexpr std::array<const char*, CONTEST_COUNT> CONTEST_KEYS{"bridge", "ring", "heist", "sumo",
                                                                     "hill"};
inline constexpr std::array<const char*, MUTATOR_COUNT> MUTATOR_KEYS{"none", "lowgrav", "ice", "wind"};

// designIds: an archetype index, or one of these.
inline constexpr i16 RANDOM_WILD = -1;
inline constexpr i16 RANDOM_SENSIBLE = -2;

struct TrialSpec {
    TrialSuite suite = TrialSuite::Archetypes;
    ContestType contest = ContestType::Bridge;
    u32 playerCount = MAX_CONTESTANTS;
    std::array<Blueprint, MAX_CONTESTANTS> designs{};
    std::array<i16, MAX_CONTESTANTS> designIds{};
    std::array<BotType, MAX_CONTESTANTS> botTypes{};
    u64 seed = 1;
    Mutator mutator = Mutator::None;
    f32 seconds = 60.0f; // play time limit (the bridge also ends finishRush after the first finish)
};

struct SeatResult {
    u8 finishPlace = 0; // 1-based
    u8 isFinished = 0;
    f32 finishTime = 0.0f;
    f32 progress = 0.0f;      // bridge: furthest x reached
    f32 distance10s = 0.0f;   // metres moved forward in the first 10 seconds
    f32 stuckFraction = 0.0f; // share of time nearly still and off the ground or upside down
    f32 breaksPerMinute = 0.0f;
    u16 breaks = 0;
    u16 ringKnockouts = 0;
    u16 goals = 0;
    u16 falls = 0;
};

struct TrialResult {
    std::array<SeatResult, MAX_CONTESTANTS> seats{};
    u64 ticks = 0;
    u64 hash = 0;
    f32 seconds = 0.0f;
    u8 isSuspicious = 0; // a Utility bot spent most of the contest stuck
};

inline constexpr f32 STUCK_SPEED = 0.25f;     // m/s
inline constexpr f32 SUSPICIOUS_STUCK = 0.8f; // share of the contest

// Runs the trial. With log, also records an input log of it (for saving suspicious trials).
TrialResult RunTrial(const Tuning& tuning, const TrialSpec& spec, InputLog* log = nullptr);

// One JSONL line. names: archetype names by index.
std::string FormatTrialJson(const TrialSpec& spec, const TrialResult& result,
                            std::span<const std::string> names);

} // namespace nuts_bolts::game
