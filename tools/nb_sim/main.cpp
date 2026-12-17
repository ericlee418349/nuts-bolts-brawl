// nb_sim: runs many bot-only contests in parallel and writes one JSON line per trial (spec 3.2).
//
//   nb_sim --out results/today [--suites archetypes,floor,random,skill,match]
//          [--contests bridge,ring,heist,sumo] [--mutators none,lowgrav,ice,wind] [--seeds 1..20]
//          [--match-seeds 1..500] [--random-blueprints 400]
//          [--threads 8] [--assets assets]
//
// Every trial owns its World, so threads share nothing but read-only data. Lines are written
// in trial order, so the output does not depend on the thread count.

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

#include <nlohmann/json.hpp>

#include "match/match.hpp"
#include "replay/input_log.hpp"
#include "blueprint/archetypes.hpp"
#include "batch/random_blueprint.hpp"
#include "batch/trial.hpp"
#include "tuning/tuning.hpp"

#ifndef NUTS_BOLTS_DEFAULT_ASSET_DIR
#define NUTS_BOLTS_DEFAULT_ASSET_DIR "assets"
#endif

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

constexpr u32 kMaxSavedRecords = 24;
constexpr f32 kRandomSeconds = 10.0f; // spec 3.4: "moves 5 m within 10 seconds"

struct SimOptions {
    std::filesystem::path out;
    std::filesystem::path assets = NUTS_BOLTS_DEFAULT_ASSET_DIR;
    std::vector<std::string> suites{"archetypes", "floor", "random", "skill", "match"};
    std::vector<ContestType> contests{ContestType::Bridge, ContestType::Ring, ContestType::Heist, ContestType::Sumo, ContestType::Hill};
    std::vector<Mutator> mutators{Mutator::None};
    u64 seedFirst = 1, seedLast = 20;
    // Whole bot matches have their own range: match-level metrics need hundreds of matches,
    // far more than the contest suites. Unset: the same range as --seeds.
    u64 matchFirst = 0, matchLast = 0;
    bool isMatchRange = false;
    u32 randomBlueprints = 400;
    u32 threads = std::max(1u, std::thread::hardware_concurrency());
};

std::vector<std::string> splitList(const std::string& s) {
    std::vector<std::string> out;
    std::stringstream in(s);
    std::string item;
    while (std::getline(in, item, ',')) {
        if (!item.empty()) {
            out.push_back(item);
        }
    }
    return out;
}

constexpr std::array<const char*, 5> kSuites{"archetypes", "floor", "random", "skill", "match"};

// A whole number: digits only, so "-1" and "abc" are refused instead of wrapping around.
bool parseCount(const std::string& v, u64& out) {
    const bool hasOnlyDigits =
        !v.empty() && v.size() <= 20 && v.find_first_not_of("0123456789") == std::string::npos;
    if (hasOnlyDigits) {
        try {
            out = std::stoull(v);
            return true;
        } catch (const std::out_of_range&) { // 20 digits past the largest u64
        }
    }
    std::fprintf(stderr, "not a whole number: '%s'\n", v.c_str());
    return false;
}

// "A..B" or "A"; B may not be below A.
bool parseRange(const std::string& v, u64& first, u64& last) {
    const std::size_t dots = v.find("..");
    if (!parseCount(v.substr(0, dots), first)) {
        return false;
    }
    last = first;
    if (dots != std::string::npos && !parseCount(v.substr(dots + 2), last)) {
        return false;
    }
    return last >= first;
}

bool parseArgs(int argc, char** argv, SimOptions& o) {
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        const bool hasValue = i + 1 < argc;
        if (!hasValue) {
            return false;
        }
        const std::string v = argv[++i];
        if (a == "--out") {
            o.out = v;
        } else if (a == "--assets") {
            o.assets = v;
        } else if (a == "--suites") {
            o.suites = splitList(v);
            for (const std::string& s : o.suites) {
                if (std::find(kSuites.begin(), kSuites.end(), s) == kSuites.end()) {
                    std::fprintf(stderr, "unknown suite '%s'\n", s.c_str());
                    return false;
                }
            }
        } else if (a == "--events") {
            o.contests.clear();
            for (const std::string& e : splitList(v)) {
                const auto it = std::find(kContestKeys.begin(), kContestKeys.end(), e);
                if (it == kContestKeys.end()) {
                    std::fprintf(stderr, "unknown event '%s'\n", e.c_str());
                    return false;
                }
                o.contests.push_back(static_cast<ContestType>(it - kContestKeys.begin()));
            }
        } else if (a == "--mutators") {
            o.mutators.clear();
            for (const std::string& m : splitList(v)) {
                const auto it = std::find(kMutatorKeys.begin(), kMutatorKeys.end(), m);
                if (it == kMutatorKeys.end()) {
                    std::fprintf(stderr, "unknown mutator '%s'\n", m.c_str());
                    return false;
                }
                o.mutators.push_back(static_cast<Mutator>(it - kMutatorKeys.begin()));
            }
            if (o.mutators.empty()) {
                return false;
            }
        } else if (a == "--seeds") {
            if (!parseRange(v, o.seedFirst, o.seedLast)) {
                std::fprintf(stderr, "--seeds %s: expected A or A..B with A <= B\n", v.c_str());
                return false;
            }
        } else if (a == "--match-seeds") {
            if (!parseRange(v, o.matchFirst, o.matchLast)) {
                std::fprintf(stderr, "--match-seeds %s: expected A or A..B with A <= B\n", v.c_str());
                return false;
            }
            if (o.matchFirst == 0) {
                // The game's --headless-match has no seed 0, so such a match could not be replayed.
                std::fprintf(stderr, "--match-seeds %s: match seeds start at 1\n", v.c_str());
                return false;
            }
            o.isMatchRange = true;
        } else if (a == "--random-blueprints") {
            u64 n = 0;
            if (!parseCount(v, n) || n > 1'000'000u) {
                return false;
            }
            o.randomBlueprints = static_cast<u32>(n);
        } else if (a == "--threads") {
            u64 n = 0;
            if (!parseCount(v, n) || n > 256u) {
                return false;
            }
            o.threads = std::max(1u, static_cast<u32>(n));
        } else {
            return false;
        }
    }
    return !o.out.empty();
}

bool wantsSuite(const SimOptions& o, const char* suite) {
    return std::find(o.suites.begin(), o.suites.end(), suite) != o.suites.end();
}

std::string readFile(const std::filesystem::path& p) {
    std::ifstream in(p, std::ios::binary);
    std::stringstream s;
    s << in.rdbuf();
    return s.str();
}

// Four indices from [0, n) (n > 0), drawn with rng: distinct while n allows, then repeating.
std::array<u32, kMaxContestants> drawFour(Pcg32& rng, u32 n) {
    std::vector<u32> pool(n);
    for (u32 i = 0; i < n; ++i) {
        pool[i] = i;
    }
    const u32 distinct = std::min(n, kMaxContestants);
    std::array<u32, kMaxContestants> out{};
    for (u32 k = 0; k < distinct; ++k) {
        const u32 j = k + rng.nextBelow(n - k);
        std::swap(pool[k], pool[j]);
        out[k] = pool[k];
    }
    for (u32 k = distinct; k < kMaxContestants; ++k) {
        out[k] = out[k % distinct];
    }
    return out;
}

// A job is either one contest trial or one whole bot match (match set; spec.seed only).
struct TrialJob {
    TrialSpec spec;
    bool isMatch = false;
};

std::vector<TrialJob> buildJobs(const SimOptions& o, const Tuning& t, const std::vector<Archetype>& lib) {
    std::vector<TrialJob> jobs;
    const u32 n = static_cast<u32>(lib.size());
    const i16 coreOnly = [&] {
        for (u32 i = 0; i < n; ++i) {
            if (lib[i].blueprint.count == 0) {
                return static_cast<i16>(i);
            }
        }
        return i16{-3};
    }();
    // Counted, so a range ending at the largest u64 still ends.
    for (u64 k = 0; k <= o.seedLast - o.seedFirst; ++k) {
        const u64 seed = o.seedFirst + k;
        for (const ContestType e : o.contests) {
            for (const Mutator mut : o.mutators) {
                // One stream per suite: running a suite alone draws what it draws in a full run.
                const u64 stream = static_cast<u64>(e) + 0x100u * static_cast<u64>(mut);
                Pcg32 rng(seed, 0x51u + stream);
                Pcg32 skillRng(seed, 0x5c110000ull + stream);
                if (wantsSuite(o, "archetypes") && n >= kMaxContestants) {
                    TrialJob j;
                    j.spec.suite = TrialSuite::Archetypes;
                    j.spec.contest = e;
                    j.spec.mutator = mut;
                    j.spec.seed = seed;
                    j.spec.seconds = t.durations.event;
                    const auto pick = drawFour(rng, n);
                    for (u32 p = 0; p < kMaxContestants; ++p) {
                        j.spec.designs[p] = lib[pick[p]].blueprint;
                        j.spec.designIds[p] = static_cast<i16>(pick[p]);
                        j.spec.botTypes[p] = BotType::Utility;
                    }
                    jobs.push_back(j);
                }
                if (wantsSuite(o, "skill") && n >= 2) {
                    // Mirror match: two designs, each driven once by Utility and once by Sloppy (a newcomer).
                    TrialJob j;
                    j.spec.suite = TrialSuite::Skill;
                    j.spec.contest = e;
                    j.spec.mutator = mut;
                    j.spec.seed = seed;
                    j.spec.seconds = t.durations.event;
                    const auto pick = drawFour(skillRng, n);
                    for (u32 p = 0; p < kMaxContestants; ++p) {
                        const u32 id = pick[p % 2];
                        j.spec.designs[p] = lib[id].blueprint;
                        j.spec.designIds[p] = static_cast<i16>(id);
                        j.spec.botTypes[p] = p < 2 ? BotType::Utility : BotType::Sloppy;
                    }
                    jobs.push_back(j);
                }
            }
        }
        // Floor: can a core-only rig cross the bridge at all? One rig alone, so the rush after
        // someone else's finish cannot cut it short; the seed picks its start slot.
        for (const Mutator mut : o.mutators) {
            if (!wantsSuite(o, "floor") || coreOnly < 0) {
                break;
            }
            TrialJob j;
            j.spec.suite = TrialSuite::Floor;
            j.spec.contest = ContestType::Bridge;
            j.spec.mutator = mut;
            j.spec.playerCount = 1;
            j.spec.seed = seed;
            j.spec.seconds = t.durations.event;
            j.spec.designIds[0] = coreOnly;
            j.spec.botTypes[0] = BotType::Utility;
            jobs.push_back(j);
        }
    }
    if (wantsSuite(o, "match")) {
        const u64 first = o.isMatchRange ? o.matchFirst : o.seedFirst;
        const u64 last = o.isMatchRange ? o.matchLast : o.seedLast;
        for (u64 k = 0; k <= last - first; ++k) {
            TrialJob j;
            j.isMatch = true;
            j.spec.seed = first + k;
            jobs.push_back(j);
        }
    }
    if (wantsSuite(o, "random")) {
        Pcg32 rng(o.seedFirst, 0x7a2du);
        const u32 trials = (o.randomBlueprints + kMaxContestants - 1) / kMaxContestants;
        for (u32 i = 0; i < trials; ++i) {
            TrialJob j;
            j.spec.suite = TrialSuite::Random;
            j.spec.contest = ContestType::Bridge;
            j.spec.seed = o.seedFirst * 1000u + i;
            j.spec.seconds = kRandomSeconds;
            const bool isWild = i % 2 == 0;
            for (u32 p = 0; p < kMaxContestants; ++p) {
                j.spec.designs[p] =
                    createRandomBlueprint(rng, isWild ? BlueprintStyle::Wild : BlueprintStyle::Sensible, t);
                j.spec.designIds[p] = isWild ? kRandomWild : kRandomSensible;
                j.spec.botTypes[p] = BotType::Utility;
            }
            jobs.push_back(j);
        }
    }
    return jobs;
}

std::string formatMatchJson(u64 seed, const MatchSummary& m) {
    nlohmann::json j;
    j["suite"] = "match";
    j["seed"] = seed;
    j["rounds"] = m.rounds;
    j["ticks"] = m.ticks;
    j["timedOut"] = m.hasTimedOut;
    char hash[17];
    std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(m.hash));
    j["hash"] = hash;
    nlohmann::json contests = nlohmann::json::array();
    nlohmann::json after = nlohmann::json::array();
    nlohmann::json budget = nlohmann::json::array();
    nlohmann::json spent = nlohmann::json::array();
    for (u32 r = 0; r < m.rounds; ++r) {
        contests.push_back(kContestKeys[static_cast<u32>(m.order[r])]);
        after.push_back(m.scoreAfter[r]);
        budget.push_back(m.budget[r]);
        spent.push_back(m.spent[r]);
    }
    j["events"] = std::move(contests);
    j["scoreAfter"] = std::move(after);
    j["budget"] = std::move(budget); // per round, per seat: the build budget
    j["spent"] = std::move(spent);   // and what the design cost (coupon taken off)
    j["pool"] = m.pool;              // each seat's dealt design pool (bot/bot_design.cpp kPools)
    j["scores"] = m.scores;
    nlohmann::json titles = nlohmann::json::array();
    for (u32 i = 0; i < m.awards; ++i) {
        titles.push_back({{"kind", kAwardNames[static_cast<u32>(m.titles[i].type)]},
                          {"player", m.titles[i].player},
                          {"value", m.titles[i].value}});
    }
    j["titles"] = std::move(titles);
    return j.dump();
}

int run(int argc, char** argv) {
    SimOptions o;
    if (!parseArgs(argc, argv, o)) {
        std::fprintf(stderr,
                     "usage: nb_sim --out DIR [--suites archetypes,floor,random,skill,match]\n"
                     "              [--events bridge,ring,heist,sumo] [--mutators none,lowgrav,ice,wind]\n"
                     "              [--seeds A..B] [--match-seeds A..B] [--random-blueprints N]\n"
                     "              [--threads N] [--assets DIR]\n");
        return 2;
    }

    if (!std::filesystem::is_directory(o.assets)) {
        std::fprintf(stderr, "no asset directory at %s\n", o.assets.string().c_str());
        return 1;
    }
    Tuning tuning = createDefaultTuning();
    std::string error;
    if (const std::string text = readFile(o.assets / "tuning.json"); !text.empty()) {
        const nlohmann::json json = nlohmann::json::parse(text, nullptr, false);
        if (json.is_discarded()) {
            error = "not valid JSON";
        }
        if (!error.empty() || !parseTuning(json, tuning, error)) {
            std::fprintf(stderr, "tuning.json: %s\n", error.c_str());
            return 1;
        }
    }
    std::vector<Archetype> lib = createBuiltinArchetypes();
    if (const std::string text = readFile(o.assets / kArchetypesFile); !text.empty()) {
        if (!parseArchetypes(text, lib, error)) {
            std::fprintf(stderr, "%s: %s\n", kArchetypesFile, error.c_str());
            return 1;
        }
    }
    std::vector<std::string> names;
    names.reserve(lib.size());
    for (const Archetype& a : lib) {
        names.push_back(a.name);
    }

    const std::vector<TrialJob> jobs = buildJobs(o, tuning, lib);
    if (jobs.empty()) {
        std::fprintf(stderr, "nothing to run: the suites, events and mutators chosen make no trials\n");
        return 1;
    }
    std::vector<std::string> lines(jobs.size());
    std::vector<u8> suspicious(jobs.size(), 0);
    std::atomic<std::size_t> next{0};
    std::atomic<std::size_t> done{0};
    const auto start = std::chrono::steady_clock::now();
    auto worker = [&] {
        for (std::size_t i = next++; i < jobs.size(); i = next++) {
            const TrialJob& job = jobs[i];
            if (job.isMatch) {
                lines[i] = formatMatchJson(job.spec.seed, runHeadlessMatch(tuning, job.spec.seed));
            } else {
                const TrialResult r = runTrial(tuning, job.spec);
                lines[i] = formatTrialJson(job.spec, r, names);
                suspicious[i] = r.isSuspicious;
            }
            const std::size_t d = ++done;
            if (d % 50 == 0 || d == jobs.size()) {
                std::fprintf(stderr, "\r%zu/%zu trials", d, jobs.size());
            }
        }
    };
    std::vector<std::thread> pool;
    const u32 threads = std::min<u32>(o.threads, static_cast<u32>(std::max<std::size_t>(jobs.size(), 1)));
    pool.reserve(threads);
    for (u32 i = 0; i < threads; ++i) {
        pool.emplace_back(worker);
    }
    for (std::thread& t : pool) {
        t.join();
    }
    const f64 seconds = std::chrono::duration<f64>(std::chrono::steady_clock::now() - start).count();
    std::fprintf(stderr, "\n");

    std::filesystem::create_directories(o.out);
    {
        std::ofstream out(o.out / "results.jsonl", std::ios::binary);
        for (const std::string& line : lines) {
            out << line << '\n';
        }
        if (!out) {
            std::fprintf(stderr, "cannot write %s\n", (o.out / "results.jsonl").string().c_str());
            return 1;
        }
    }

    // Suspicious trials are run again with recording on (the result is the same, so only
    // they pay for it) and saved for --replay.
    u32 saved = 0;
    for (std::size_t i = 0; i < jobs.size() && saved < kMaxSavedRecords; ++i) {
        if (suspicious[i] == 0) {
            continue;
        }
        const TrialSpec& spec = jobs[i].spec;
        InputLog log;
        runTrial(tuning, spec, &log);
        std::filesystem::create_directories(o.out / "suspicious");
        const std::filesystem::path path =
            o.out / "suspicious" /
            (std::string(kSuiteNames[static_cast<u32>(spec.suite)]) + "_" +
             kContestKeys[static_cast<u32>(spec.contest)] + "_seed" + std::to_string(spec.seed) + "_trial" +
             std::to_string(i) + ".nbrec");
        if (!saveInputLog(path.string().c_str(), log, error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            continue;
        }
        ++saved;
    }

    nlohmann::json run;
    run["trials"] = jobs.size();
    run["seeds"] = std::to_string(o.seedFirst) + ".." + std::to_string(o.seedLast);
    run["threads"] = threads;
    run["seconds"] = seconds;
    run["suspiciousSaved"] = saved;
    char hash[17];
    std::snprintf(hash, sizeof hash, "%016llx", static_cast<unsigned long long>(hashTuning(tuning)));
    run["tuningHash"] = hash;
    std::ofstream(o.out / "run.json") << run.dump(2) << '\n';
    std::printf("nb_sim: %zu trials on %u threads in %.1f s, %u suspicious saved -> %s\n", jobs.size(),
                threads, seconds, saved, (o.out / "results.jsonl").string().c_str());
    return 0;
}

} // namespace

// Exceptions (a full disk, a bad allocation, a JSON library error) end the run with a message
// instead of std::terminate.
int main(int argc, char** argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
}
