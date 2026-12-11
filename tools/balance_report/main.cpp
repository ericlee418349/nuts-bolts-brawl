// balance_report: reads po_sim's results.jsonl and writes the Markdown balance report
// (spec 3.4). Reports only: the exit code says whether it could write the report, never
// whether the numbers are in range (spec 3.7, until M5 calibrates the targets).
//
//   balance_report --in results/today/results.jsonl --out docs/balance/today.md
//                  [--title 2026-12-11] [--assets assets]

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include <nlohmann/json.hpp>

#include "sim/balance.hpp"
#include "tuning/tuning.hpp"

#ifndef PROSTHETIC_DEFAULT_ASSET_DIR
#define PROSTHETIC_DEFAULT_ASSET_DIR "assets"
#endif

using namespace prosthetic;
using namespace prosthetic::game;

namespace {

bool readFile(const std::filesystem::path& p, std::string& out) {
    std::ifstream in(p, std::ios::binary);
    if (!in) {
        return false;
    }
    std::stringstream s;
    s << in.rdbuf();
    out = s.str();
    return true;
}

} // namespace

int main(int argc, char** argv) {
    std::filesystem::path in, out, assets = PROSTHETIC_DEFAULT_ASSET_DIR;
    std::string title = "（未命名）";
    for (int i = 1; i + 1 < argc; i += 2) {
        const std::string a = argv[i];
        if (a == "--in") {
            in = argv[i + 1];
        } else if (a == "--out") {
            out = argv[i + 1];
        } else if (a == "--title") {
            title = argv[i + 1];
        } else if (a == "--assets") {
            assets = argv[i + 1];
        } else {
            in.clear();
            break;
        }
    }
    if (in.empty() || out.empty() || argc % 2 == 0) {
        std::fprintf(stderr,
                     "usage: balance_report --in results.jsonl --out report.md [--title T] [--assets DIR]\n");
        return 2;
    }

    std::string text, error;
    Tuning tuning = defaultTuning();
    if (readFile(assets / "tuning.json", text)) {
        const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
        if (json.is_discarded() || !parseTuning(json, tuning, error)) {
            std::fprintf(stderr, "tuning.json: %s\n", error.c_str());
            return 1;
        }
    }
    BalanceTargets targets;
    if (!readFile(assets / kBalanceTargetsFile, text) || !parseBalanceTargets(text, targets, error)) {
        std::fprintf(stderr, "%s: %s\n", kBalanceTargetsFile, error.empty() ? "cannot read" : error.c_str());
        return 1;
    }
    if (!readFile(in, text)) {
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

    const BalanceMetrics m = computeMetrics(lines, tuning);
    if (out.has_parent_path()) {
        std::filesystem::create_directories(out.parent_path());
    }
    std::ofstream file(out, std::ios::binary);
    file << renderReport(m, targets, title);
    if (!file) {
        std::fprintf(stderr, "cannot write %s\n", out.string().c_str());
        return 1;
    }
    std::printf("balance_report: %u trials -> %s\n", m.trials, out.string().c_str());
    return 0;
}
