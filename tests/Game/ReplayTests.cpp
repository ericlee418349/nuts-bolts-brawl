#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "AllocCounter.hpp"
#include "Arena/Arena.hpp"
#include "Arena/ContestArena.hpp"
#include "Arena/ReplayArena.hpp"
#include "Blueprint/StarterBlueprint.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/Singleton.hpp"
#include "Match/MatchFlow.hpp"
#include "Replay/InputLog.hpp"
#include "Replay/StateHash.hpp"
#include "Rig/RigComponents.hpp"
#include "Sandbox/SandboxLevel.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

// One bots-only contest, recorded by the match flow.
const InputLog& GetRecordedContest() {
    static const InputLog LOG = [] {
        MatchOptions o;
        o.isBotsOnly = true;
        o.rounds = 1;
        o.seed = 5;
        MatchFlow m(CreateDefaultTuning(), o);
        while (m.State().phase != MatchPhase::Results && m.tick < 60ull * 60ull * 5ull) {
            m.Step({});
        }
        REQUIRE(m.Stage().logs[0] != nullptr);
        return *m.Stage().logs[0];
    }();
    return LOG;
}

std::string MakeTempPath(const char* name) {
    return (std::filesystem::temp_directory_path() / name).string();
}

} // namespace

TEST_CASE("replay: a recorded contest re-simulates with the same hash every tick", "[game][replay]") {
    const InputLog& log = GetRecordedContest();
    REQUIRE(log.isTruncated == 0);
    REQUIRE(log.playStart != NOT_STARTED);
    REQUIRE(log.ticks.size() > log.playStart);
    const ReplayCheck first = VerifyInputLog(log);
    const ReplayCheck second = VerifyInputLog(log);
    REQUIRE(first.firstMismatch == NO_MISMATCH);
    REQUIRE(second.firstMismatch == NO_MISMATCH);
    REQUIRE(first.ticks == log.ticks.size());
    REQUIRE(first.finalHash == second.finalHash);
    REQUIRE(first.finalHash == log.ticks.back().hash);
}

TEST_CASE("replay: a changed input is caught at the tick it changes", "[game][replay]") {
    InputLog log = GetRecordedContest();
    const u32 at = log.playStart + 30;
    log.ticks[at].frames[0].moveX =
        static_cast<i8>(log.ticks[at].frames[0].moveX == 0 ? 127 : -log.ticks[at].frames[0].moveX);
    log.ticks[at].frames[0].buttons ^= 0x0F;
    const ReplayCheck check = VerifyInputLog(log);
    REQUIRE(check.firstMismatch != NO_MISMATCH);
    REQUIRE(check.firstMismatch >= at);
}

TEST_CASE("replay: input logs survive a save and load", "[game][replay]") {
    const InputLog& log = GetRecordedContest();
    const std::string path = MakeTempPath("nb_test_roundtrip.nbrec");
    std::string error;
    REQUIRE(SaveInputLog(path.c_str(), log, error));
    InputLog loaded;
    REQUIRE(LoadInputLog(path.c_str(), loaded, error));
    REQUIRE(loaded.setup.contest == log.setup.contest);
    REQUIRE(loaded.setup.seed == log.setup.seed);
    REQUIRE(loaded.playStart == log.playStart);
    REQUIRE(loaded.ticks.size() == log.ticks.size());
    REQUIRE(HashTuning(loaded.tuning) == HashTuning(log.tuning));
    const ReplayCheck check = VerifyInputLog(loaded);
    REQUIRE(check.firstMismatch == NO_MISMATCH);
    REQUIRE(check.finalHash == log.ticks.back().hash);
    std::filesystem::remove(path);
}

TEST_CASE("replay: damaged input log files are rejected", "[game][replay]") {
    const InputLog& log = GetRecordedContest();
    const std::string path = MakeTempPath("nb_test_damaged.nbrec");
    std::string error;
    REQUIRE(SaveInputLog(path.c_str(), log, error));
    std::vector<char> bytes;
    {
        std::ifstream in(path, std::ios::binary);
        bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    const auto writeAndLoad = [&](const std::vector<char>& content) {
        {
            std::ofstream out(path, std::ios::binary | std::ios::trunc);
            out.write(content.data(), static_cast<std::streamsize>(content.size()));
        }
        InputLog out;
        std::string err;
        return LoadInputLog(path.c_str(), out, err);
    };
    std::vector<char> truncated(bytes.begin(), bytes.end() - 7);
    REQUIRE_FALSE(writeAndLoad(truncated));
    std::vector<char> badMagic = bytes;
    badMagic[0] = 'X';
    REQUIRE_FALSE(writeAndLoad(badMagic));
    std::vector<char> headerOnly(bytes.begin(), bytes.begin() + 12);
    REQUIRE_FALSE(writeAndLoad(headerOnly));
    REQUIRE(writeAndLoad(bytes));
    std::vector<char> oldVersion = bytes;
    oldVersion[5] = 1; // the u16 version right after "NBREC"
    oldVersion[6] = 0;
    REQUIRE_FALSE(writeAndLoad(oldVersion));
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(oldVersion.data(), static_cast<std::streamsize>(oldVersion.size()));
    }
    InputLog old;
    REQUIRE_FALSE(LoadInputLog(path.c_str(), old, error));
    REQUIRE(error.find("version 1") != std::string::npos);
    std::filesystem::remove(path);
    InputLog none;
    REQUIRE_FALSE(LoadInputLog(MakeTempPath("nb_test_missing.nbrec").c_str(), none, error));
}

TEST_CASE("replay: the contest's mutator is saved with the log", "[game][replay]") {
    InputLog log = GetRecordedContest();
    log.setup.mutator = Mutator::LowGravity;
    const std::string path = MakeTempPath("nb_test_mutator.nbrec");
    std::string error;
    REQUIRE(SaveInputLog(path.c_str(), log, error));
    InputLog loaded;
    REQUIRE(LoadInputLog(path.c_str(), loaded, error));
    REQUIRE(loaded.setup.mutator == Mutator::LowGravity);
    std::filesystem::remove(path);
}

// Archetypes, chunks, entity slots and query-cache catch-up scans: grow only when the World
// meets a component set or an entity count for the first time, or a query first sees an
// archetype made earlier. Those ticks are warmup by the memory rules (docs/architecture.md).
// Each count only ever goes up and each is compared on its own: in a sum, a chunk handed back
// to the pool could cancel a query's catch-up scan in the same tick.
struct Structure {
    u64 archetypes;
    u64 entitySlots;
    u64 archetypesScanned;
    u64 chunksOwned; // live and pooled: the pool never frees one
    bool operator==(const Structure&) const = default;
};

Structure CaptureStructure(const ecs::World& w) {
    return Structure{w.ArchetypeCount(), w.EntitySlotCount(), w.GetQueryCacheStats().archetypesScanned,
                     w.Chunks().LiveChunks() + w.Chunks().PooledChunks()};
}

TEST_CASE("replay: contest ticks allocate only while a World grows", "[game][replay][alloc]") {
    ContestSetup setup;
    setup.contest = GENERATE(ContestType::Bridge, ContestType::Ring, ContestType::Heist, ContestType::Hill);
    for (u32 p = 0; p < MAX_CONTESTANTS; ++p) {
        setup.designs[p] = CreateStarterBlueprint(p);
    }
    const Tuning tuning = CreateDefaultTuning();
    auto arena = CreateContestArena(tuning, setup);
    AttachInputLog(*arena, setup, tuning, GetContestTickBudget(tuning));
    StartContest(*arena);
    std::array<InputFrame, MAX_CONTESTANTS> frames{};
    u32 steadyTicks = 0;
    for (u32 t = 0; t < 1800; ++t) {
        for (u32 p = 0; p < MAX_CONTESTANTS; ++p) {
            frames[p] = CreateScriptedDriveInput(t, p);
        }
        const Structure before = CaptureStructure(arena->world);
        const Structure eventsBefore = CaptureStructure(arena->events);
        const test::AllocScope scope;
        arena->Step(frames);
        const u64 allocs = scope.CountSinceStart();
        const u64 lastSize = test::GetLastAllocationSize(); // before INFO allocates
        if (CaptureStructure(arena->world) == before && CaptureStructure(arena->events) == eventsBefore) {
            INFO("tick " << t << ", event " << static_cast<int>(setup.contest) << ", last allocation "
                         << lastSize << " bytes");
            REQUIRE(allocs == 0);
            ++steadyTicks;
        }
    }
    REQUIRE(steadyTicks > 1500);
}

TEST_CASE("replay: the state hash sees rig timers and meters, not only bodies", "[game][replay]") {
    ContestSetup setup;
    setup.contest = ContestType::Bridge;
    setup.playerCount = 2;
    setup.designs[0] = CreateStarterBlueprint(1); // has a thruster
    setup.designs[1] = CreateStarterBlueprint(1);
    setup.seed = 4;
    auto arena = CreateContestArena(CreateDefaultTuning(), setup);
    ecs::World& w = arena->world;
    const u64 base = ComputeSimulationHash(w);
    const auto changes = [&](auto&& poke) {
        poke();
        return ComputeSimulationHash(w) != base;
    };
    Rig* rig = nullptr;
    w.Query<Rig>().Each([&](ecs::Entity, Rig& r) { rig = rig == nullptr ? &r : rig; });
    REQUIRE(rig != nullptr);
    const f32 cooldown = rig->jumpCooldown;
    REQUIRE(changes([&] { rig->jumpCooldown = cooldown + 0.5f; }));
    rig->jumpCooldown = cooldown;
    REQUIRE(ComputeSimulationHash(w) == base);
    Thruster* jet = nullptr;
    w.Query<Thruster>().Each([&](ecs::Entity, Thruster& t) { jet = jet == nullptr ? &t : jet; });
    REQUIRE(jet != nullptr);
    REQUIRE(changes([&] { jet->fuel += 1.0f; }));
}
