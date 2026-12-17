#pragma once

#include <array>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include <nlohmann/json.hpp>

#include "Contest/ContestComponents.hpp"
#include "Tuning/Tuning.hpp"

namespace nuts_bolts::game {

// Turns nb_sim's JSON lines into the metrics of spec 3.4 and renders the balance report.
// samples == 0 means the run had no data for the metric ("no data", never a division by 0).

// Reference designs that are meant to be weak (assets/archetypes.json): they still play in the
// archetype suite, but rotation only asks whether the real designs take turns at the top.
inline constexpr std::array<std::string_view, 2> BASELINE_ARCHETYPES{"core-only", "one-key"};

struct Metric {
    f64 value = 0.0;
    u32 samples = 0;
};

struct ArchetypeStats {
    u32 appearances = 0;
    u32 wins = 0;
    f64 WinRate() const { return appearances > 0 ? static_cast<f64>(wins) / appearances : 0.0; }
};

struct ContestBalance {
    std::map<std::string, ArchetypeStats> archetypes; // by name, sorted for stable output
    Metric topArchetypeShare;                         // wins of the best archetype / trials
    // Its wins / the trials it entered. The share above can never pass the archetype's share of
    // the entries (1/4 to 2/5), so only this one shows a design that wins most of its races.
    Metric topArchetypeWinRate;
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
    std::array<ContestBalance, CONTEST_COUNT> contests{};
    Metric rotation; // share of non-baseline archetypes that won and made some contest's top 3
    std::vector<std::string> neverTop3;
    // Party
    Metric comebackRate;
    Metric scoreSpread;
    u32 trials = 0;
    u32 suspicious = 0;
    u32 skipped = 0; // lines that were not valid trial records
};

// tuning: for the largest possible score spread (placement points).
BalanceMetrics ComputeMetrics(std::span<const std::string> lines, const Tuning& tuning);

// Target ranges keyed like assets/balance_targets.json ({"name":{"min":x,"max":y}}).
struct TargetRange {
    f64 min = -1e300;
    f64 max = 1e300;
    bool isGated = true; // "gate": false reports the metric but never fails a strict run
};
using BalanceTargets = std::map<std::string, TargetRange>;
inline constexpr const char* BALANCE_TARGETS_FILE = "balance_targets.json";
bool ParseBalanceTargets(const std::string& text, BalanceTargets& out, std::string& error);

enum class TargetStatus : u8 { NoData, InRange, OutOfRange, NoTarget };
TargetStatus CheckTarget(const Metric& m, const BalanceTargets& targets, const std::string& key);

// Keys of the gated metrics that are out of range, in report order; per-contest metrics are
// named "<contest>.<key>", e.g. "bridge.viableArchetypes". balance_report --strict fails on any.
std::vector<std::string> ListGatedFailures(const BalanceMetrics& m, const BalanceTargets& targets);

// The contest trials run under one mutator (lines without a mutator count as none). Match lines
// and lines that are not JSON are left out.
std::vector<std::string> FilterLinesByMutator(std::span<const std::string> lines, Mutator mutator);

// Markdown, in Chinese like the other docs. title: e.g. the run date.
std::string RenderReport(const BalanceMetrics& m, const BalanceTargets& targets, const std::string& title);

// Markdown section: the main metrics again for each mutator's trials alone (byMutator from
// ComputeMetrics over FilterLinesByMutator), so one mutator cannot hide in the mixed numbers.
std::string RenderMutatorSection(const std::array<BalanceMetrics, MUTATOR_COUNT>& byMutator,
                                 const BalanceTargets& targets);

} // namespace nuts_bolts::game
