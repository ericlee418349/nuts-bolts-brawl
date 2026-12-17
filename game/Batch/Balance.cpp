#include "Batch/Balance.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>

#include "Batch/Trial.hpp"
#include "Match/MatchFlow.hpp"
#include "Parts/PartCatalog.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f64 PLAYABLE_DISTANCE = 5.0; // metres in the first 10 seconds (spec 3.4)
constexpr u32 TOP_COUNT = 3;           // "in a contest's top 3"

void AddSample(Metric& m, f64 v) {
    m.value += v;
    ++m.samples;
}

void FinishMean(Metric& m) {
    if (m.samples > 0) {
        m.value /= m.samples;
    }
}

f64 ComputeMedian(std::vector<f64> v) {
    std::sort(v.begin(), v.end());
    const std::size_t n = v.size();
    return n % 2 == 1 ? v[n / 2] : (v[n / 2 - 1] + v[n / 2]) * 0.5;
}

i32 FindContestIndex(const std::string& key) {
    for (u32 i = 0; i < CONTEST_COUNT; ++i) {
        if (key == CONTEST_KEYS[i]) {
            return static_cast<i32>(i);
        }
    }
    return -1;
}

constexpr f64 VIABLE_SHARE = 0.8;

struct ContestWork {
    u32 trials = 0;
    std::array<f64, PART_TYPE_COUNT> winnerParts{};
};

void FinishContest(ContestBalance& e, const ContestWork& work) {
    if (work.trials == 0 || e.archetypes.empty()) {
        return;
    }
    u32 bestWins = 0;
    f64 meanRate = 0.0;
    const ArchetypeStats* best = nullptr;
    for (const auto& [name, s] : e.archetypes) {
        meanRate += s.WinRate();
        if (s.wins > bestWins) {
            bestWins = s.wins;
            best = &s;
            e.topArchetype = name;
        }
    }
    meanRate /= static_cast<f64>(e.archetypes.size());
    e.topArchetypeShare = {static_cast<f64>(bestWins) / work.trials, work.trials};
    e.topArchetypeWinRate = {best != nullptr ? best->WinRate() : 0.0,
                             best != nullptr ? best->appearances : 0u};
    // Viable: wins at least 80% of a fair share. Measured against the mean, lifting a weak
    // design pulls the bar up and can drop others below it; a share does not move like that.
    u32 viable = 0;
    for (const auto& [name, s] : e.archetypes) {
        viable += s.WinRate() >= VIABLE_SHARE * meanRate ? 1u : 0u;
    }
    e.viableArchetypes = {static_cast<f64>(viable), work.trials};
    f64 total = 0.0;
    for (const f64 c : work.winnerParts) {
        total += c;
    }
    if (total > 0.0) {
        f64 h = 0.0;
        for (const f64 c : work.winnerParts) {
            if (c > 0.0) {
                const f64 p = c / total;
                h -= p * std::log(p);
            }
        }
        e.partEntropy = {h / std::log(static_cast<f64>(PART_TYPE_COUNT)), work.trials};
    }
}

// The best three by win rate, among those that won at all: a design with no wins is not in
// anybody's top 3, however few designs won.
std::vector<std::string> ListTopNames(const ContestBalance& e) {
    std::vector<std::pair<std::string, ArchetypeStats>> v(e.archetypes.begin(), e.archetypes.end());
    std::stable_sort(v.begin(), v.end(),
                     [](const auto& a, const auto& b) { return a.second.WinRate() > b.second.WinRate(); });
    std::vector<std::string> out;
    for (std::size_t i = 0; i < v.size() && i < TOP_COUNT && v[i].second.wins > 0; ++i) {
        out.push_back(v[i].first);
    }
    return out;
}

bool IsBaseline(const std::string& name) {
    return std::find(BASELINE_ARCHETYPES.begin(), BASELINE_ARCHETYPES.end(), name) !=
           BASELINE_ARCHETYPES.end();
}

} // namespace

BalanceMetrics ComputeMetrics(std::span<const std::string> lines, const Tuning& tuning) {
    BalanceMetrics m;
    std::vector<f64> stuck;
    std::array<ContestWork, CONTEST_COUNT> work{};
    std::set<std::string> archetypeNames;

    for (const std::string& line : lines) {
        if (line.empty()) {
            continue;
        }
        const nlohmann::json j = nlohmann::json::parse(line, nullptr, false);
        if (j.is_discarded() || !j.is_object() || !j.contains("suite") || !j["suite"].is_string()) {
            ++m.skipped;
            continue;
        }
        const std::string suite = j["suite"].get<std::string>();
        if (suite == "match") {
            const auto after = j.find("scoreAfter");
            // A match stopped at the tick limit has no final standings to measure.
            if (after == j.end() || !after->is_array() || after->empty() || j.value("timedOut", false)) {
                ++m.skipped;
                continue;
            }
            const std::vector<f64> first = (*after)[0].get<std::vector<f64>>();
            const std::vector<f64> last = after->back().get<std::vector<f64>>();
            // Who won the match: the final scores, awards included (older runs lack them).
            const auto scores = j.find("scores");
            const std::vector<f64> endScores =
                scores != j.end() && scores->is_array() ? scores->get<std::vector<f64>>() : last;
            if (first.empty() || first.size() != last.size() || endScores.size() != first.size()) {
                ++m.skipped;
                continue;
            }
            ++m.trials;
            const f64 lead = *std::max_element(first.begin(), first.end());
            const f64 champion = *std::max_element(endScores.begin(), endScores.end());
            bool hasLeaderWon = false;
            for (std::size_t p = 0; p < first.size(); ++p) {
                hasLeaderWon = hasLeaderWon || (first[p] == lead && endScores[p] == champion);
            }
            const f64 best = *std::max_element(last.begin(), last.end());
            AddSample(m.comebackRate, hasLeaderWon ? 0.0 : 1.0);
            const f64 rounds = static_cast<f64>(after->size());
            const f64 maxPerRound = static_cast<f64>(tuning.placementPoints[0] - tuning.placementPoints[3]);
            const f64 worst = *std::min_element(last.begin(), last.end());
            if (maxPerRound > 0.0) {
                AddSample(m.scoreSpread, (best - worst) / (rounds * maxPerRound));
            }
            continue;
        }

        const auto seats = j.find("seats");
        if (seats == j.end() || !seats->is_array() || seats->empty()) {
            ++m.skipped;
            continue;
        }
        ++m.trials;
        m.suspicious += j.value("suspicious", false) ? 1u : 0u;
        const i32 ev = FindContestIndex(j.value("event", std::string()));

        if (suite == "floor") {
            for (const nlohmann::json& s : *seats) {
                AddSample(m.floorFinishRate, s.value("finished", false) ? 1.0 : 0.0);
            }
        } else if (suite == "random") {
            for (const nlohmann::json& s : *seats) {
                const bool isWild = s.value("design", std::string()) == "random-wild";
                AddSample(isWild ? m.playableWild : m.playableSensible,
                          s.value("distance10s", 0.0) >= PLAYABLE_DISTANCE ? 1.0 : 0.0);
            }
        } else if (suite == "skill") {
            for (const nlohmann::json& s : *seats) {
                if (s.value("place", 0) == 1) {
                    AddSample(m.skillGap, s.value("bot", std::string()) == "utility" ? 1.0 : 0.0);
                }
            }
        } else if (suite == "archetypes" && ev >= 0) {
            ContestBalance& e = m.contests[static_cast<u32>(ev)];
            ContestWork& w = work[static_cast<u32>(ev)];
            ++w.trials;
            for (const nlohmann::json& s : *seats) {
                const std::string name = s.value("design", std::string("unknown"));
                if (!IsBaseline(name)) {
                    archetypeNames.insert(name);
                }
                ArchetypeStats& a = e.archetypes[name];
                ++a.appearances;
                stuck.push_back(s.value("stuck", 0.0));
                AddSample(m.breaksPerMinute, s.value("breaksPerMinute", 0.0));
                if (s.value("place", 0) == 1) {
                    ++a.wins;
                    const auto parts = s.find("parts");
                    if (parts != s.end() && parts->is_array()) {
                        for (u32 t = 0; t < PART_TYPE_COUNT && t < parts->size(); ++t) {
                            w.winnerParts[t] += (*parts)[t].get<f64>();
                        }
                    }
                }
            }
        }
    }

    FinishMean(m.floorFinishRate);
    FinishMean(m.playableWild);
    FinishMean(m.playableSensible);
    FinishMean(m.breaksPerMinute);
    FinishMean(m.skillGap);
    FinishMean(m.comebackRate);
    FinishMean(m.scoreSpread);
    if (!stuck.empty()) {
        m.stuckMedian = {ComputeMedian(stuck), static_cast<u32>(stuck.size())};
    }
    std::set<std::string> inTop;
    u32 contestsWithData = 0;
    for (u32 i = 0; i < CONTEST_COUNT; ++i) {
        FinishContest(m.contests[i], work[i]);
        if (work[i].trials > 0) {
            ++contestsWithData;
            for (const std::string& n : ListTopNames(m.contests[i])) {
                inTop.insert(n);
            }
        }
    }
    if (contestsWithData > 0 && !archetypeNames.empty()) {
        for (const std::string& n : archetypeNames) {
            if (inTop.count(n) == 0) {
                m.neverTop3.push_back(n);
            }
        }
        m.rotation = {static_cast<f64>(archetypeNames.size() - m.neverTop3.size()) /
                          static_cast<f64>(archetypeNames.size()),
                      static_cast<u32>(archetypeNames.size())};
    }
    return m;
}

bool ParseBalanceTargets(const std::string& text, BalanceTargets& out, std::string& error) {
    const nlohmann::json j = nlohmann::json::parse(text, nullptr, false);
    if (j.is_discarded() || !j.is_object()) {
        error = "not a JSON object";
        return false;
    }
    BalanceTargets parsed;
    for (const auto& [key, value] : j.items()) {
        if (!value.is_object()) {
            error = key + ": expected {\"min\":x,\"max\":y}";
            return false;
        }
        TargetRange r;
        if (value.contains("min")) {
            if (!value["min"].is_number()) {
                error = key + ".min must be a number";
                return false;
            }
            r.min = value["min"].get<f64>();
        }
        if (value.contains("max")) {
            if (!value["max"].is_number()) {
                error = key + ".max must be a number";
                return false;
            }
            r.max = value["max"].get<f64>();
        }
        if (value.contains("gate")) {
            if (!value["gate"].is_boolean()) {
                error = key + ".gate must be true or false";
                return false;
            }
            r.isGated = value["gate"].get<bool>();
        }
        parsed[key] = r;
    }
    out = std::move(parsed);
    return true;
}

TargetStatus CheckTarget(const Metric& m, const BalanceTargets& targets, const std::string& key) {
    if (m.samples == 0) {
        return TargetStatus::NoData;
    }
    const auto it = targets.find(key);
    if (it == targets.end()) {
        return TargetStatus::NoTarget;
    }
    constexpr f64 EPSILON = 1e-9;
    return m.value >= it->second.min - EPSILON && m.value <= it->second.max + EPSILON
               ? TargetStatus::InRange
               : TargetStatus::OutOfRange;
}

std::vector<std::string> ListGatedFailures(const BalanceMetrics& m, const BalanceTargets& targets) {
    std::vector<std::string> out;
    const auto check = [&](const Metric& metric, const std::string& key, const std::string& name) {
        const auto it = targets.find(key);
        if (it != targets.end() && it->second.isGated &&
            CheckTarget(metric, targets, key) == TargetStatus::OutOfRange) {
            out.push_back(name);
        }
    };
    const std::array<std::pair<const Metric*, const char*>, 6> difficulty{{
        {&m.floorFinishRate, "floorFinishRate"},
        {&m.playableWild, "playableWild"},
        {&m.playableSensible, "playableSensible"},
        {&m.stuckMedian, "stuckMedian"},
        {&m.breaksPerMinute, "breaksPerMinute"},
        {&m.skillGap, "skillGap"},
    }};
    for (const auto& [metric, key] : difficulty) {
        check(*metric, key, key);
    }
    for (u32 i = 0; i < CONTEST_COUNT; ++i) {
        const ContestBalance& e = m.contests[i];
        const std::string prefix = std::string(CONTEST_KEYS[i]) + ".";
        check(e.topArchetypeShare, "topArchetypeShare", prefix + "topArchetypeShare");
        check(e.topArchetypeWinRate, "topArchetypeWinRate", prefix + "topArchetypeWinRate");
        check(e.viableArchetypes, "viableArchetypes", prefix + "viableArchetypes");
        check(e.partEntropy, "partEntropy", prefix + "partEntropy");
    }
    check(m.rotation, "rotation", "rotation");
    check(m.comebackRate, "comebackRate", "comebackRate");
    check(m.scoreSpread, "scoreSpread", "scoreSpread");
    return out;
}

std::vector<std::string> FilterLinesByMutator(std::span<const std::string> lines, Mutator mutator) {
    std::vector<std::string> out;
    const std::string want = MUTATOR_KEYS[static_cast<u32>(mutator)];
    for (const std::string& line : lines) {
        const nlohmann::json j = nlohmann::json::parse(line, nullptr, false);
        if (j.is_discarded() || !j.is_object() || j.value("suite", std::string()) == "match") {
            continue;
        }
        if (j.value("mutator", std::string("none")) == want) {
            out.push_back(line);
        }
    }
    return out;
}

namespace {

std::string FormatNumber(const char* f, f64 v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, f, v);
    return buf;
}

std::string FormatPercent(f64 v) {
    return FormatNumber("%.0f%%", v * 100.0);
}

std::string FormatTargetRange(const BalanceTargets& targets, const std::string& key, bool isPercent) {
    const auto it = targets.find(key);
    if (it == targets.end()) {
        return "—";
    }
    auto show = [&](f64 v) { return isPercent ? FormatPercent(v) : FormatNumber("%.2g", v); };
    const bool hasMin = it->second.min > -1e299;
    const bool hasMax = it->second.max < 1e299;
    if (hasMin && hasMax) {
        return show(it->second.min) + "–" + show(it->second.max);
    }
    return hasMin ? "≥ " + show(it->second.min) : "≤ " + show(it->second.max);
}

const char* GetStatusText(TargetStatus s) {
    switch (s) {
    case TargetStatus::InRange:
        return "✅ 在範圍內";
    case TargetStatus::OutOfRange:
        return "⚠️ 超出範圍";
    case TargetStatus::NoTarget:
        return "（未設目標）";
    case TargetStatus::NoData:
        break;
    }
    return "— 無資料";
}

bool IsUngated(const BalanceTargets& targets, const std::string& key) {
    const auto it = targets.find(key);
    return it != targets.end() && !it->second.isGated;
}

void AppendReportRow(std::string& out, const char* label, const Metric& m, const BalanceTargets& targets,
                     const std::string& key, bool isPercent) {
    const std::string value = m.samples == 0
                                  ? std::string("無資料")
                                  : (isPercent ? FormatPercent(m.value) : FormatNumber("%.2f", m.value));
    out += "| " + std::string(label) + " | " + value + " | " + std::to_string(m.samples) + " | " +
           FormatTargetRange(targets, key, isPercent) + " | " + GetStatusText(CheckTarget(m, targets, key)) +
           (IsUngated(targets, key) && CheckTarget(m, targets, key) == TargetStatus::OutOfRange ? "（不擋）"
                                                                                                : "") +
           " |\n";
}

} // namespace

std::string RenderReport(const BalanceMetrics& m, const BalanceTargets& targets, const std::string& title) {
    std::string out = "# 平衡報告 " + title + "\n\n";
    out += "由 `nb_sim` 跑出、`balance_report` 產生。共 " + std::to_string(m.trials) + " 場，可疑場次 " +
           std::to_string(m.suspicious) + " 場";
    if (m.skipped > 0) {
        out += "，略過 " + std::to_string(m.skipped) + " 行無法解析的資料";
    }
    out += "。目標範圍在 `assets/balance_targets.json`；每晚 CI 用 `balance_report --strict` 產生，"
           "超出範圍就失敗，只有標成 `\"gate\": false` 的指標只報告（狀態欄寫「不擋」）。\n\n";

    out += "## 難易度\n\n| 指標 | 數值 | 樣本 | 目標 | 狀態 |\n|---|---|---|---|---|\n";
    AppendReportRow(out, "保底完成率（只有核心，窄橋）", m.floorFinishRate, targets, "floorFinishRate", true);
    AppendReportRow(out, "亂拼可玩率（隨便拼）", m.playableWild, targets, "playableWild", true);
    AppendReportRow(out, "亂拼可玩率（合理拼）", m.playableSensible, targets, "playableSensible", true);
    AppendReportRow(out, "卡住時間比（中位數）", m.stuckMedian, targets, "stuckMedian", true);
    AppendReportRow(out, "斷肢率（每人每分鐘）", m.breaksPerMinute, targets, "breaksPerMinute", false);
    AppendReportRow(out, "技巧差距（Utility 對 Sloppy 勝率）", m.skillGap, targets, "skillGap", true);

    out += "\n## 自由度\n\n| 項目 | 最強原型 | 最強原型占比 | 最強原型勝率 | 可行原型數 | 零件使用熵 "
           "|\n|---|---|---|---|---|---|\n";
    for (u32 i = 0; i < CONTEST_COUNT; ++i) {
        const ContestBalance& e = m.contests[i];
        if (e.topArchetypeShare.samples == 0) {
            out += "| " + std::string(CONTEST_KEYS[i]) + " | 無資料 | — | — | — | — |\n";
            continue;
        }
        auto cell = [&](const Metric& v, const char* key, const char* format) {
            const char* mark = CheckTarget(v, targets, key) == TargetStatus::OutOfRange ? " ⚠️" : "";
            return (format == nullptr ? FormatPercent(v.value) : FormatNumber(format, v.value)) + mark;
        };
        out += "| " + std::string(CONTEST_KEYS[i]) + " | " + e.topArchetype + " | " +
               cell(e.topArchetypeShare, "topArchetypeShare", nullptr) + " | " +
               cell(e.topArchetypeWinRate, "topArchetypeWinRate", nullptr) + " | " +
               cell(e.viableArchetypes, "viableArchetypes", "%.0f") + " | " +
               cell(e.partEntropy, "partEntropy", "%.2f") + " |\n";
    }
    out += "\n目標：最強原型占比 " + FormatTargetRange(targets, "topArchetypeShare", true) +
           "，最強原型勝率（它出場的場次中贏的比例） " +
           FormatTargetRange(targets, "topArchetypeWinRate", true) + "，可行原型數 " +
           FormatTargetRange(targets, "viableArchetypes", false) + "，零件使用熵 " +
           FormatTargetRange(targets, "partEntropy", false) + "。\n\n";
    out += "| 指標 | 數值 | 樣本 | 目標 | 狀態 |\n|---|---|---|---|---|\n";
    AppendReportRow(out, "跨項目輪替（進過某項目前 3 名的原型）", m.rotation, targets, "rotation", true);
    if (!m.neverTop3.empty()) {
        out += "\n沒有進過任何項目前 3 名：";
        for (std::size_t i = 0; i < m.neverTop3.size(); ++i) {
            out += (i > 0 ? "、" : "") + std::string("`") + m.neverTop3[i] + "`";
        }
        out += "。\n";
    }

    out += "\n### 各項目的原型勝率\n\n| 原型 |";
    for (u32 i = 0; i < CONTEST_COUNT; ++i) {
        out += " " + std::string(CONTEST_KEYS[i]) + " |";
    }
    out += "\n|---|";
    for (u32 i = 0; i < CONTEST_COUNT; ++i) {
        out += "---|";
    }
    out += "\n";
    std::set<std::string> names;
    for (const ContestBalance& e : m.contests) {
        for (const auto& [name, s] : e.archetypes) {
            names.insert(name);
        }
    }
    for (const std::string& name : names) {
        out += "| " + name + " |";
        for (const ContestBalance& e : m.contests) {
            const auto it = e.archetypes.find(name);
            if (it == e.archetypes.end() || it->second.appearances == 0) {
                out += " — |";
            } else {
                out += " " + FormatPercent(it->second.WinRate()) + "（" + std::to_string(it->second.wins) +
                       "/" + std::to_string(it->second.appearances) + "）|";
            }
        }
        out += "\n";
    }

    out += "\n## 派對\n\n| 指標 | 數值 | 樣本 | 目標 | 狀態 |\n|---|---|---|---|---|\n";
    AppendReportRow(out, "翻盤率", m.comebackRate, targets, "comebackRate", true);
    AppendReportRow(out, "分差（÷ 理論最大分差）", m.scoreSpread, targets, "scoreSpread", true);

    out += "\n## 注意\n\n"
           "- 機器人有 Utility（通用）、Sloppy（反應慢、偶爾按錯的新手）和 "
           "Masher（亂按）三種；每種原型專屬的 Scripted 節奏還沒有做，"
           "所以「機器人可信度」一欄暫缺，結論要用真人試玩校正（規格 3.7）。\n"
           "- 可疑場次（Utility 機器人大部分時間卡住）存在 `suspicious/*.nbrec`，"
           "可以用 `nuts_bolts --replay` 在遊戲內重播。\n";
    return out;
}

std::string RenderMutatorSection(const std::array<BalanceMetrics, MUTATOR_COUNT>& byMutator,
                                 const BalanceTargets& targets) {
    static constexpr std::array<const char*, MUTATOR_COUNT> LABELS{"沒有變異", "低重力", "冰面", "強風"};
    std::string out = "\n## 依變異分開\n\n同樣的指標，只算某一種變異的場次（不含整場比賽）。"
                      "⚠️ 是超出範圍；混在一起時被其他變異拉平的問題會在這裡看到。\n\n"
                      "| 變異 | 場數 | 保底完成率 | 斷肢率 | 技巧差距 |";
    for (u32 i = 0; i < CONTEST_COUNT; ++i) {
        out += " " + std::string(CONTEST_KEYS[i]) + " 最強原型 |";
    }
    out += "\n|---|---|---|---|---|";
    for (u32 i = 0; i < CONTEST_COUNT; ++i) {
        out += "---|";
    }
    out += "\n";
    const auto cell = [&](const Metric& v, const char* key, bool isPercent) {
        if (v.samples == 0) {
            return std::string("—");
        }
        const char* mark = CheckTarget(v, targets, key) == TargetStatus::OutOfRange ? " ⚠️" : "";
        return (isPercent ? FormatPercent(v.value) : FormatNumber("%.2f", v.value)) + mark;
    };
    for (u32 k = 0; k < MUTATOR_COUNT; ++k) {
        const BalanceMetrics& m = byMutator[k];
        out += "| " + std::string(LABELS[k]) + " | " + std::to_string(m.trials) + " | " +
               cell(m.floorFinishRate, "floorFinishRate", true) + " | " +
               cell(m.breaksPerMinute, "breaksPerMinute", false) + " | " +
               cell(m.skillGap, "skillGap", true) + " |";
        for (const ContestBalance& e : m.contests) {
            out += e.topArchetypeShare.samples == 0
                       ? std::string(" — |")
                       : " " + e.topArchetype + " " + cell(e.topArchetypeShare, "topArchetypeShare", true) +
                             " |";
        }
        out += "\n";
    }
    return out;
}

} // namespace nuts_bolts::game
