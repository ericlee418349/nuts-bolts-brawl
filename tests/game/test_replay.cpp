#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

#include "alloc_counter.hpp"
#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "match/match.hpp"
#include "replay/input_log.hpp"
#include "replay/snapshot.hpp"
#include "sandbox/sandbox_level.hpp"

using namespace prosthetic;
using namespace prosthetic::game;

namespace {

// One bots-only event, recorded by the match flow.
const InputLog& recordedEvent() {
    static const InputLog log = [] {
        MatchOptions o;
        o.botsOnly = true;
        o.rounds = 1;
        o.seed = 5;
        MatchFlow m(defaultTuning(), o);
        while (m.state().phase != MatchPhase::Results && m.tick < 60ull * 60ull * 5ull) {
            m.step({});
        }
        REQUIRE(m.stage().logs[0] != nullptr);
        return *m.stage().logs[0];
    }();
    return log;
}

std::string tempPath(const char* name) {
    return (std::filesystem::temp_directory_path() / name).string();
}

} // namespace

TEST_CASE("replay: a recorded event re-simulates with the same hash every tick", "[game][replay]") {
    const InputLog& log = recordedEvent();
    REQUIRE(log.truncated == 0);
    REQUIRE(log.playStart != kNotStarted);
    REQUIRE(log.ticks.size() > log.playStart);
    const ReplayCheck first = verifyInputLog(log);
    const ReplayCheck second = verifyInputLog(log);
    REQUIRE(first.firstMismatch == kNoMismatch);
    REQUIRE(second.firstMismatch == kNoMismatch);
    REQUIRE(first.ticks == log.ticks.size());
    REQUIRE(first.finalHash == second.finalHash);
    REQUIRE(first.finalHash == log.ticks.back().hash);
}

TEST_CASE("replay: a changed input is caught at the tick it changes", "[game][replay]") {
    InputLog log = recordedEvent();
    const u32 at = log.playStart + 30;
    log.ticks[at].frames[0].moveX =
        static_cast<i8>(log.ticks[at].frames[0].moveX == 0 ? 127 : -log.ticks[at].frames[0].moveX);
    log.ticks[at].frames[0].buttons ^= 0x0F;
    const ReplayCheck check = verifyInputLog(log);
    REQUIRE(check.firstMismatch != kNoMismatch);
    REQUIRE(check.firstMismatch >= at);
}

TEST_CASE("replay: input logs survive a save and load", "[game][replay]") {
    const InputLog& log = recordedEvent();
    const std::string path = tempPath("po_test_roundtrip.porec");
    std::string error;
    REQUIRE(saveInputLog(path.c_str(), log, error));
    InputLog loaded;
    REQUIRE(loadInputLog(path.c_str(), loaded, error));
    REQUIRE(loaded.setup.id == log.setup.id);
    REQUIRE(loaded.setup.seed == log.setup.seed);
    REQUIRE(loaded.playStart == log.playStart);
    REQUIRE(loaded.ticks.size() == log.ticks.size());
    REQUIRE(hashTuning(loaded.tuning) == hashTuning(log.tuning));
    const ReplayCheck check = verifyInputLog(loaded);
    REQUIRE(check.firstMismatch == kNoMismatch);
    REQUIRE(check.finalHash == log.ticks.back().hash);
    std::filesystem::remove(path);
}

TEST_CASE("replay: damaged input log files are rejected", "[game][replay]") {
    const InputLog& log = recordedEvent();
    const std::string path = tempPath("po_test_damaged.porec");
    std::string error;
    REQUIRE(saveInputLog(path.c_str(), log, error));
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
        return loadInputLog(path.c_str(), out, err);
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
    oldVersion[5] = 1; // the u16 version right after "POREC"
    oldVersion[6] = 0;
    REQUIRE_FALSE(writeAndLoad(oldVersion));
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(oldVersion.data(), static_cast<std::streamsize>(oldVersion.size()));
    }
    InputLog old;
    REQUIRE_FALSE(loadInputLog(path.c_str(), old, error));
    REQUIRE(error.find("version 1") != std::string::npos);
    std::filesystem::remove(path);
    InputLog none;
    REQUIRE_FALSE(loadInputLog(tempPath("po_test_missing.porec").c_str(), none, error));
}

TEST_CASE("replay: the event's mutator is saved with the log", "[game][replay]") {
    InputLog log = recordedEvent();
    log.setup.mutator = Mutator::LowGravity;
    const std::string path = tempPath("po_test_mutator.porec");
    std::string error;
    REQUIRE(saveInputLog(path.c_str(), log, error));
    InputLog loaded;
    REQUIRE(loadInputLog(path.c_str(), loaded, error));
    REQUIRE(loaded.setup.mutator == Mutator::LowGravity);
    std::filesystem::remove(path);
}

// Archetypes, chunks, entity slots and query-cache catch-up scans: grows only when the World
// meets a component set or an entity count for the first time, or a query first sees an
// archetype made earlier. Those ticks are warmup by the memory rules (docs/architecture.md).
u64 structureSize(const ecs::World& w) {
    u64 n = w.archetypeCount() + w.entitySlotCount() + w.queryCacheStats().archetypesScanned;
    for (u32 a = 0; a < w.archetypeCount(); ++a) {
        n += w.archetype(a).chunkCount();
    }
    return n;
}

TEST_CASE("replay: event ticks allocate only while the World grows", "[game][replay][alloc]") {
    EventSetup setup;
    setup.id = GENERATE(EventId::Bridge, EventId::Ring, EventId::Heist);
    for (u32 p = 0; p < kMaxContestants; ++p) {
        setup.designs[p] = starterBlueprint(p);
    }
    const Tuning tuning = defaultTuning();
    auto arena = createEventArena(tuning, setup);
    attachInputLog(*arena, setup, tuning, eventTickBudget(tuning));
    attachSnapshots(*arena, tuning);
    startEvent(*arena);
    std::array<InputFrame, kMaxContestants> frames{};
    u32 steadyTicks = 0;
    for (u32 t = 0; t < 1800; ++t) {
        for (u32 p = 0; p < kMaxContestants; ++p) {
            frames[p] = scriptedDriveInput(t, p);
        }
        const u64 before = structureSize(arena->world);
        const test::AllocScope scope;
        arena->step(frames);
        const u64 allocs = scope.count();
        if (structureSize(arena->world) == before) {
            INFO("tick " << t);
            REQUIRE(allocs == 0);
            ++steadyTicks;
        }
    }
    REQUIRE(steadyTicks > 1500);
}

namespace {

std::unique_ptr<Arena> bridgeArena() {
    EventSetup setup;
    setup.id = EventId::Bridge;
    for (u32 p = 0; p < kMaxContestants; ++p) {
        setup.designs[p] = starterBlueprint(p);
    }
    return createEventArena(defaultTuning(), setup);
}

void runScripted(Arena& arena, u32 ticks) {
    std::array<InputFrame, kMaxContestants> frames{};
    for (u32 i = 0; i < ticks; ++i) {
        const u64 t = arena.tick;
        for (u32 p = 0; p < kMaxContestants; ++p) {
            frames[p] = scriptedDriveInput(t, p);
        }
        arena.step(frames);
    }
}

u32 bodyCount(ecs::World& w) {
    u32 n = 0;
    w.query<physics::RigidBody, physics::Pose>().each(
        [&](ecs::Entity, const physics::RigidBody&, const physics::Pose&) { ++n; });
    return n;
}

} // namespace

TEST_CASE("snapshots: frames come at replay.hz and the ring overwrites the oldest", "[game][replay]") {
    Tuning t = defaultTuning();
    t.replay.bufferSeconds = 1.0f; // 20 frames
    auto arena = bridgeArena();
    attachSnapshots(*arena, t);
    startEvent(*arena);
    const SnapshotRing& ring = ecs::singleton<SnapshotRing>(arena->world);
    REQUIRE(ring.interval == 3);
    REQUIRE(ring.capacity == 21);
    runScripted(*arena, 300);
    REQUIRE(ring.written == 100);
    REQUIRE(oldestFrame(ring) == 79);
    REQUIRE(frameAt(ring, 78) == nullptr);
    REQUIRE(frameAt(ring, 100) == nullptr);
    REQUIRE(frameAt(ring, 79) != nullptr);
    REQUIRE(frameAt(ring, 99)->tick == 297);
    REQUIRE(frameAt(ring, 79)->tick == 237);
    REQUIRE(frameForTick(ring, 297) == 99);
    REQUIRE(frameForTick(ring, 296) == 98);
    REQUIRE(frameForTick(ring, 5) == 79); // clamped to what is left
    REQUIRE(samplesAt(ring, 99).size() == bodyCount(arena->world));
    REQUIRE(samplesAt(ring, 78).empty());
}

TEST_CASE("snapshots: a body's shapes go into the library once", "[game][replay]") {
    auto arena = bridgeArena();
    attachSnapshots(*arena, defaultTuning());
    const SnapshotRing& ring = ecs::singleton<SnapshotRing>(arena->world);
    arena->step(std::array<InputFrame, kMaxContestants>{});
    const std::size_t sets = ring.sets.size();
    REQUIRE(sets == bodyCount(arena->world));
    for (int i = 0; i < 30; ++i) {
        arena->step(std::array<InputFrame, kMaxContestants>{});
    }
    REQUIRE(ring.sets.size() == sets); // nothing new appeared, nothing was captured again
    for (const BodySample& s : samplesAt(ring, endFrame(ring) - 1)) {
        REQUIRE(s.set != kNoShapeSet);
        REQUIRE_FALSE(shapesOf(ring, s.set).empty());
    }
}

TEST_CASE("snapshots: changed shapes are captured again", "[game][replay]") {
    EventSetup setup;
    setup.id = EventId::Ring; // the platform shrinks by rebuilding its shape
    for (u32 p = 0; p < kMaxContestants; ++p) {
        setup.designs[p] = starterBlueprint(p);
    }
    auto arena = createEventArena(defaultTuning(), setup);
    attachSnapshots(*arena, defaultTuning());
    startEvent(*arena);
    const SnapshotRing& ring = ecs::singleton<SnapshotRing>(arena->world);
    const ecs::Entity platform = ecs::singleton<RingState>(arena->world).platform;
    arena->step(std::array<InputFrame, kMaxContestants>{});
    const u16 before = ring.byIndex[platform.index()].set;
    runScripted(*arena, 60 * 50);
    const u16 after = ring.byIndex[platform.index()].set;
    REQUIRE(before != kNoShapeSet);
    REQUIRE(after != kNoShapeSet);
    REQUIRE(after != before);
    const std::span<const ShapeDesc> a = shapesOf(ring, before);
    const std::span<const ShapeDesc> b = shapesOf(ring, after);
    REQUIRE(a.size() == 1);
    REQUIRE(b.size() == 1);
    REQUIRE(b[0].points[1].x - b[0].points[0].x < a[0].points[1].x - a[0].points[0].x); // narrower
}

TEST_CASE("snapshots: a full library or frame drops bodies instead of failing", "[game][replay]") {
    auto arena = bridgeArena();
    SnapshotLimits limits;
    limits.maxSets = 5;
    limits.bodiesPerFrame = 8;
    attachSnapshots(*arena, defaultTuning(), limits);
    startEvent(*arena);
    runScripted(*arena, 120);
    const SnapshotRing& ring = ecs::singleton<SnapshotRing>(arena->world);
    REQUIRE(ring.libraryFull == 1);
    REQUIRE(ring.sets.size() == 5);
    const std::span<const BodySample> last = samplesAt(ring, endFrame(ring) - 1);
    REQUIRE(last.size() == 8);
    u32 missing = 0;
    for (const BodySample& s : last) {
        missing += s.set == kNoShapeSet ? 1u : 0u;
    }
    REQUIRE(missing == 3);
}
