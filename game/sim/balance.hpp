#pragma once

#include <array>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "event/event_components.hpp"
#include "tuning/tuning.hpp"

namespace prosthetic::game {

// Turns po_sim's JSON lines into the metrics of spec 3.4 and renders the balance report.
// samples == 0 means the run had no data for the metric ("no data", never a division by 0).

// Reference designs that are meant to be weak (assets/archetypes.json): they still play in the
// archetype suite, but rotation only asks whether the real designs take turns at the top.
inline constexpr std::array<std::string_view, 2> kBaselineArchetypes{"core-only", "one-key"};

struct Metric {
    f64 value = 0.0;
    u32 samples = 0;
};

struct ArchetypeStats {
    u32 appearances = 0;
    u32 wins = 0;
    f64 winRate() const { return appearances > 0 ? static_cast<f64>(wins) / appearances : 0.0; }
};

struct EventBalance {
    std::map<std::string, ArchetypeStats> archetypes; // by name, sorted for stable output
    Metric topArchetypeShare;                         // wins of the best archetype / trials
    std::string topArchetype;
    Metric viableArchetypes; // archetypes with a win rate above the mean win rate
    Metric partEntropy;      // normalised entropy of part types on winning rigs
};

struct BalanceMetrics {
    // Floor and ceiling
    Metric floorFinishRate;
    Metric playableWild;
    Metric playableSensible;
    Metric stuckMedian;
    Metric breaksPerMinute;
    Metric skillGap;
    // Freedom
    std::array<EventBalance, kEventCount> events{};
    Metric rotation; // share of non-baseline archetypes that won and made some event's top 3
    std::vector<std::string> neverTop3;
    // Party
    Metric highlightDensity;
    Metric comebackRate;
    Metric scoreSpread;
    u32 trials = 0;
    u32 suspicious = 0;
    u32 skipped = 0; // lines that were not valid trial records
};

// tuning: for the largest possible score spread (placement and vote points).
BalanceMetrics computeMetrics(std::span<const std::string> lines, const Tuning& tuning);

// Target ranges keyed like assets/balance_targets.json ({"name":{"min":x,"max":y}}).
struct TargetRange {
    f64 min = -1e300;
    f64 max = 1e300;
};
using BalanceTargets = std::map<std::string, TargetRange>;
inline constexpr const char* kBalanceTargetsFile = "balance_targets.json";
bool parseBalanceTargets(const std::string& text, BalanceTargets& out, std::string& error);

enum class TargetStatus : u8 { NoData, InRange, OutOfRange, NoTarget };
TargetStatus checkTarget(const Metric& m, const BalanceTargets& targets, const std::string& key);

// Markdown, in Chinese like the other docs. title: e.g. the run date.
std::string renderReport(const BalanceMetrics& m, const BalanceTargets& targets, const std::string& title);

} // namespace prosthetic::game
