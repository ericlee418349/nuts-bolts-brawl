#include "app/cli_modes.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include "app/app_config.hpp"
#include "arena/replay_arena.hpp"
#include "blueprint/archetypes.hpp"
#include "blueprint/blueprint_code.hpp"
#include "core/input_frame.hpp"
#include "ecs/scheduler.hpp"
#include "event/events.hpp"
#include "match/match.hpp"
#include "replay/input_log.hpp"
#include "sandbox/sandbox_level.hpp"

namespace nuts_bolts::app {

int runHeadless(nuts_bolts::u64 ticks) {
    const nuts_bolts::u64 digest = nuts_bolts::game::runScriptedSandbox(ticks, kPlayers);
    std::printf("ticks=%llu hash=%016llx\n", static_cast<unsigned long long>(ticks),
                static_cast<unsigned long long>(digest));
    return 0;
}

int runHeadlessMatch(nuts_bolts::u64 seed, const char* recordDir) {
    const nuts_bolts::game::MatchSummary m =
        nuts_bolts::game::runHeadlessMatch(nuts_bolts::game::createDefaultTuning(), seed);
    std::printf("seed=%llu events=", static_cast<unsigned long long>(seed));
    for (nuts_bolts::u32 r = 0; r < m.rounds; ++r) {
        std::printf("%s%s", r == 0 ? "" : ",", nuts_bolts::game::getContestRules(m.order[r]).name);
    }
    std::printf(" scores=%u,%u,%u,%u ticks=%llu hash=%016llx\n", m.scores[0], m.scores[1], m.scores[2],
                m.scores[3], static_cast<unsigned long long>(m.ticks),
                static_cast<unsigned long long>(m.hash));
    if (m.hasTimedOut) {
        std::fprintf(stderr, "match did not reach the final before the tick limit\n");
    }
    const int status = m.hasTimedOut ? 1 : 0;
    if (recordDir == nullptr) {
        return status;
    }
    std::error_code made;
    std::filesystem::create_directories(recordDir, made);
    if (made) {
        std::fprintf(stderr, "cannot create %s: %s\n", recordDir, made.message().c_str());
        return 1;
    }
    for (nuts_bolts::u32 r = 0; r < m.rounds; ++r) {
        if (m.logs[r] == nullptr) {
            continue;
        }
        char path[512];
        std::snprintf(path, sizeof path, "%s/seed%llu_round%u.nbrec", recordDir,
                      static_cast<unsigned long long>(seed), r + 1);
        std::string error;
        if (!nuts_bolts::game::saveInputLog(path, *m.logs[r], error)) {
            std::fprintf(stderr, "%s\n", error.c_str());
            return 1;
        }
        std::printf("record %s\n", path);
    }
    return status;
}

int runProfileMatch(nuts_bolts::u64 seed) {
    using Clock = std::chrono::steady_clock;
    nuts_bolts::game::MatchOptions o;
    o.isBotsOnly = true;
    o.seed = seed;
    nuts_bolts::game::MatchFlow m(nuts_bolts::game::createDefaultTuning(), o);
    const std::array<nuts_bolts::InputFrame, 4> none{};
    std::vector<double> playMs;
    playMs.reserve(std::size_t{60} * 60 * 6);
    struct SystemShare {
        const char* name;
        double ms;
    };
    std::vector<SystemShare> shares;
    double totalMs = 0.0;
    constexpr nuts_bolts::u64 kLimit = 60ULL * 60ULL * 30ULL;
    while (m.state().phase != nuts_bolts::game::MatchPhase::Final && m.tick < kLimit) {
        const auto t0 = Clock::now();
        m.step(none);
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
        totalMs += ms;
        if (m.state().phase != nuts_bolts::game::MatchPhase::Play || m.stage().arena == nullptr) {
            continue;
        }
        playMs.push_back(ms);
        for (const nuts_bolts::ecs::SystemStat& st : m.stage().arena->scheduler.systemStats()) {
            auto it = std::find_if(shares.begin(), shares.end(),
                                   [&](const SystemShare& sh) { return std::strcmp(sh.name, st.name) == 0; });
            if (it == shares.end()) {
                shares.push_back(SystemShare{st.name, 0.0});
                it = shares.end() - 1;
            }
            it->ms += st.lastMs;
        }
    }
    if (playMs.empty()) {
        return 1;
    }
    double playTotal = 0.0;
    for (const double v : playMs) {
        playTotal += v;
    }
    std::sort(playMs.begin(), playMs.end());
    const double p99 = playMs[std::min(playMs.size() - 1, playMs.size() * 99 / 100)];
    std::printf("seed=%llu ticks=%llu whole match %.1f ms (%.0f ticks/s)\n",
                static_cast<unsigned long long>(seed), static_cast<unsigned long long>(m.tick), totalMs,
                static_cast<double>(m.tick) / (totalMs / 1000.0));
    std::printf("event ticks=%zu mean %.1f us p99 %.1f us max %.1f us (budget 16667 us)\n", playMs.size(),
                1000.0 * playTotal / static_cast<double>(playMs.size()), 1000.0 * p99,
                1000.0 * playMs.back());
    std::sort(shares.begin(), shares.end(),
              [](const SystemShare& a, const SystemShare& b) { return a.ms > b.ms; });
    for (const SystemShare& sh : shares) {
        std::printf("  %-20s %6.2f us/tick %5.1f%%\n", sh.name,
                    1000.0 * sh.ms / static_cast<double>(playMs.size()), 100.0 * sh.ms / playTotal);
    }
    return 0;
}

int verifyReplay(const char* path) {
    nuts_bolts::game::InputLog log;
    std::string error;
    if (!nuts_bolts::game::loadInputLog(path, log, error)) {
        std::fprintf(stderr, "%s: %s\n", path, error.c_str());
        return 1;
    }
    const nuts_bolts::game::ReplayCheck check = nuts_bolts::game::verifyInputLog(log);
    if (check.firstMismatch != nuts_bolts::game::kNoMismatch) {
        std::printf("replay mismatch tick=%u of %u\n", check.firstMismatch, check.ticks);
        return 1;
    }
    std::printf("replay ok ticks=%u hash=%016llx\n", check.ticks,
                static_cast<unsigned long long>(check.finalHash));
    return 0;
}

int printBlueprintCodes() {
    for (const game::Archetype& a : game::createBuiltinArchetypes()) {
        std::printf("%-10s %s\n", a.name.c_str(), game::encodeBlueprint(a.blueprint).c_str());
    }
    return 0;
}

} // namespace nuts_bolts::app
