#pragma once

#include <array>
#include <span>
#include <string>

#include "blueprint/blueprint.hpp"
#include "bot/bot.hpp"
#include "event/events.hpp"
#include "replay/replay_components.hpp"
#include "tuning/tuning.hpp"

namespace prosthetic::game {

// One simulated event for the batch simulator (spec 3.2): four seats, each with a design and
// a bot, run headless to the end (or a time limit) while the metrics of spec 3.4 are
// counted. Independent of everything else, so trials run in parallel, one World each.

enum class TrialSuite : u8 { Archetypes, Floor, Random, Skill, Count };
inline constexpr std::array<const char*, static_cast<u32>(TrialSuite::Count)> kSuiteNames{
    "archetypes", "floor", "random", "skill"};
inline constexpr std::array<const char*, kEventCount> kEventKeys{"bridge", "ring", "heist", "sumo"};
inline constexpr std::array<const char*, kMutatorCount> kMutatorKeys{"none", "lowgrav", "ice", "wind"};

// designIds: an archetype index, or one of these.
inline constexpr i16 kRandomWild = -1;
inline constexpr i16 kRandomSensible = -2;

struct TrialSpec {
    TrialSuite suite = TrialSuite::Archetypes;
    EventId event = EventId::Bridge;
    u32 players = kMaxContestants;
    std::array<Blueprint, kMaxContestants> designs{};
    std::array<i16, kMaxContestants> designIds{};
    std::array<BotKind, kMaxContestants> bots{};
    u64 seed = 1;
    Mutator mutator = Mutator::None;
    f32 seconds = 60.0f; // play time limit (the bridge also ends finishRush after the first finish)
};

struct SeatResult {
    u8 place = 0; // 1-based
    u8 finished = 0;
    f32 finishTime = 0.0f;
    f32 progress = 0.0f;      // bridge: furthest x reached
    f32 distance10s = 0.0f;   // metres moved forward in the first 10 seconds
    f32 stuckFraction = 0.0f; // share of time nearly still and off the ground or upside down
    f32 breaksPerMinute = 0.0f;
    u16 breaks = 0;
    u16 kos = 0;
    u16 goals = 0;
    u16 falls = 0;
};

struct TrialResult {
    std::array<SeatResult, kMaxContestants> seats{};
    u64 ticks = 0;
    u64 hash = 0;
    f32 seconds = 0.0f;
    u32 highlights = 0; // detected moments scoring at least kHighlightThreshold
    u8 suspicious = 0;  // a Utility bot spent most of the event stuck
};

inline constexpr f32 kHighlightThreshold = 4.0f;
inline constexpr f32 kStuckSpeed = 0.25f;     // m/s
inline constexpr f32 kSuspiciousStuck = 0.8f; // share of the event

// Runs the trial. With log, also records an input log of it (for saving suspicious trials).
TrialResult runTrial(const Tuning& tuning, const TrialSpec& spec, InputLog* log = nullptr);

// One JSONL line. names: archetype names by index.
std::string trialJson(const TrialSpec& spec, const TrialResult& result, std::span<const std::string> names);

} // namespace prosthetic::game
