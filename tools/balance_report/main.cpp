// balance_report: reads nb_sim's results.jsonl and writes the Markdown balance report
// (spec 3.4), with the main metrics split by mutator. Exit codes: 0 written, 1 cannot read or
// write, 2 usage; with --strict, 3 when a gated metric is out of range (the report is still
// written, and the failing keys are printed).
//
//   balance_report --in results/today/results.jsonl --out docs/balance/today.md
//                  [--title 2026-12-11] [--assets assets] [--strict]

#include <array>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "Batch/Balance.hpp"
#include "Tuning/Tuning.hpp"

#ifndef NUTS_BOLTS_DEFAULT_ASSET_DIR
#define NUTS_BOLTS_DEFAULT_ASSET_DIR "assets"
#endif

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

bool ReadFile(const std::filesystem::path& p, std::string& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) {
        return false;
    }
    std::stringstream s;
    s << in.rdbuf();
    out = s.str();
    return true;
}

int Run(int argc, char** argv) {
    std::filesystem::path in, out, assets = NUTS_BOLTS_DEFAULT_ASSET_DIR;
    std::string title = "（未命名）";
    bool isStrict = false;
    bool shouldPrintUsage = false;
    for (int i = 1; i < argc && !shouldPrintUsage; ++i) {
        const std::string a = argv[i];
        const bool hasValue = i + 1 < argc;
        if (a == "--strict") {
            isStrict = true;
        } else if (a == "--in" && hasValue) {
            in = argv[++i];
        } else if (a == "--out" && hasValue) {
            out = argv[++i];
        } else if (a == "--title" && hasValue) {
            title = argv[++i];
        } else if (a == "--assets" && hasValue) {
            assets = argv[++i];
        } else {
            shouldPrintUsage = true;
        }
    }
    if (shouldPrintUsage || in.empty() || out.empty()) {
        std::fprintf(stderr,
                     "usage: balance_report --in results.jsonl --out report.md [--title T] [--assets DIR] "
                     "[--strict]\n");
        return 2;
    }

    std::string text, error;
    Tuning tuning = CreateDefaultTuning();
    if (ReadFile(assets / "tuning.json", text)) {
        const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
        if (json.is_discarded() || !ParseTuning(json, tuning, error)) {
            std::fprintf(stderr, "tuning.json: %s\n", error.c_str());
            return 1;
        }
    }
    BalanceTargets targets;
    if (!ReadFile(assets / BALANCE_TARGETS_FILE, text) || !ParseBalanceTargets(text, targets, error)) {
        std::fprintf(stderr, "%s: %s\n", BALANCE_TARGETS_FILE, error.empty() ? "cannot read" : error.c_str());
        return 1;
    }
    if (!ReadFile(in, text)) {
        std::fprintf(stderr, "cannot read %s\n", in.string().c_str());
        return 1;
    }
    std::vector<std::string> lines;
    std::stringstream s(text);
    for (std::string line; std::getline(s, line);) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        lines.push_back(std::move(line));
    }

    const BalanceMetrics m = ComputeMetrics(lines, tuning);
    std::array<BalanceMetrics, MUTATOR_COUNT> byMutator;
    for (u32 k = 0; k < MUTATOR_COUNT; ++k) {
        byMutator[k] = ComputeMetrics(FilterLinesByMutator(lines, static_cast<Mutator>(k)), tuning);
    }
    if (out.has_parent_path()) {
        std::filesystem::create_directories(out.parent_path());
    }
    std::ofstream file(out, std::ios::binary);
    file << RenderReport(m, targets, title) << RenderMutatorSection(byMutator, targets);
    if (!file) {
        std::fprintf(stderr, "cannot write %s\n", out.string().c_str());
        return 1;
    }
    std::printf("balance_report: %u trials -> %s\n", m.trials, out.string().c_str());
    const std::vector<std::string> failures = ListGatedFailures(m, targets);
    for (const std::string& key : failures) {
        std::fprintf(stderr, "out of range: %s\n", key.c_str());
    }
    return isStrict && !failures.empty() ? 3 : 0;
}

} // namespace

// Exceptions (a full disk, a bad allocation, a JSON library error) end the run with a message
// instead of std::terminate.
int main(int argc, char** argv) {
    try {
        return Run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
