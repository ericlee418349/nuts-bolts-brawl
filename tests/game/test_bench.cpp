#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include "bench/bench.hpp"
#include "blueprint/starter_blueprint.hpp"
#include "event/event_components.hpp"
#include "rig/rig_components.hpp"
#include "sandbox/sandbox_level.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

BenchPlayer freshPlayer(const Tuning& t) {
    BenchPlayer bp{};
    bp.budget = t.budget.initial;
    bp.preview = PartType::Wheel;
    return bp;
}

BenchCommand pick(PartType type) {
    return BenchCommand{BenchCommandKind::ChoosePart, static_cast<u8>(type)};
}

BenchCommand socket(u8 index) {
    return BenchCommand{BenchCommandKind::SelectSocket, index};
}

} // namespace

TEST_CASE("bench commands: pick a socket, pick a part, toggle its keys, remove it", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    applyBenchCommand(bp, socket(2), t);
    REQUIRE(bp.cursor == 2);
    REQUIRE(bp.selected == 1);
    applyBenchCommand(bp, pick(PartType::Wheel), t);
    REQUIRE(bp.design.count == 1);
    REQUIRE(bp.design.nodes[0].socket == 2);
    REQUIRE(bp.design.nodes[0].bind[0] == 1); // wheels drive on key 1
    REQUIRE(bp.message == BenchMessage::Placed);
    // The part's sockets come after its own in the list, so the cursor still points at it.
    applyBenchCommand(bp, pick(PartType::Piston), t);
    REQUIRE(bp.design.count == 1);
    REQUIRE(bp.design.nodes[0].type == PartType::Piston);
    REQUIRE(bp.message == BenchMessage::Replaced);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::CycleKey, 3}, t);
    REQUIRE(bp.design.nodes[0].bind[3] == 1);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::Remove, 2}, t);
    REQUIRE(bp.design.count == 0);
    REQUIRE(bp.message == BenchMessage::Removed);
    REQUIRE(bp.cursor == 2); // the emptied socket stays chosen
    REQUIRE(bp.selected == 1);
}

TEST_CASE("bench: a part with no socket chosen asks for a socket first", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    applyBenchCommand(bp, pick(PartType::Wheel), t);
    REQUIRE(bp.design.count == 0);
    REQUIRE(bp.message == BenchMessage::PickSocketFirst);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::CycleKey, 0}, t);
    REQUIRE(bp.design.count == 0);
}

TEST_CASE("bench step follows the selection", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    REQUIRE(benchStep(bp) == 1);
    applyBenchCommand(bp, socket(0), t);
    REQUIRE(benchStep(bp) == 2);
    applyBenchCommand(bp, pick(PartType::Arm), t);
    REQUIRE(benchStep(bp) == 3);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::Remove, 0}, t);
    REQUIRE(benchStep(bp) == 2);
}

TEST_CASE("bench: an edit over budget is refused and leaves the design as it was", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    bp.budget = partStats(t, PartType::Wheel).cost; // room for exactly one wheel
    applyBenchCommand(bp, socket(0), t);
    applyBenchCommand(bp, pick(PartType::Wheel), t);
    applyBenchCommand(bp, socket(1), t);
    const Blueprint before = bp.design;
    applyBenchCommand(bp, pick(PartType::Wheel), t);
    REQUIRE(bp.design.count == before.count);
    REQUIRE(bp.message == BenchMessage::OverBudget);
}

TEST_CASE("bench commands: out-of-range arguments change nothing", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    applyBenchCommand(bp, socket(200), t);
    REQUIRE(bp.selected == 0);
    applyBenchCommand(bp, socket(0), t);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::ChoosePart, static_cast<u8>(kPartTypeCount)}, t);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::CycleKey, 0}, t); // no part there
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::CycleKey, 9}, t);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::Remove, 0}, t);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::Remove, 200}, t);
    REQUIRE(bp.design.count == 0);
}

TEST_CASE("bench commands: a new part takes the first key no part uses", "[game][bench]") {
    Blueprint b;
    REQUIRE(suggestKey(b, PartType::Wheel) == 0);
    REQUIRE(suggestKey(b, PartType::Piston) == 1);
    i32 n = kNoNode;
    REQUIRE(addPart(b, kCoreParent, 0, PartType::Piston, &n) == EditResult::Ok);
    b.nodes[static_cast<u32>(n)].bind[1] = 1;
    REQUIRE(suggestKey(b, PartType::Piston) == 2);
    b.nodes[static_cast<u32>(n)].bind[2] = -1;
    b.nodes[static_cast<u32>(n)].bind[3] = 1;
    REQUIRE(suggestKey(b, PartType::Piston) == 1); // all taken: key 2 again
    REQUIRE(suggestKey(b, PartType::Wheel) == 0);
}

TEST_CASE("bench: the test rig drives without switching modes", "[game][bench]") {
    const Tuning t = defaultTuning();
    BuildBench bench(t, 1);
    std::array<InputFrame, 1> in{};
    bench.step(in); // first tick builds the empty rig
    BenchSandbox* sb = bench.world.get<BenchSandbox>(bench.playerEntity(0));
    const ecs::Entity first = sb->rig;
    REQUIRE(sb->arena->world.alive(first));

    bench.command(0, socket(5));
    bench.command(0, pick(PartType::Wheel));
    bench.step(in); // respawns the rig with the wheel
    REQUIRE(sb->rig != first);
    REQUIRE_FALSE(sb->arena->world.alive(first));
    REQUIRE(sb->arena->world.get<RigDesign>(sb->rig)->blueprint.count == 1);

    const f32 x0 = sb->arena->world.get<physics::Pose>(sb->rig)->position.x;
    in[0].moveX = 100;
    in[0].buttons = actionButton(0);
    for (int i = 0; i < 90; ++i) {
        bench.step(in);
    }
    REQUIRE(sb->arena->world.get<physics::Pose>(sb->rig)->position.x > x0 + 1.0f);
}

TEST_CASE("reset puts the test rig back at the start", "[game][bench]") {
    const Tuning t = defaultTuning();
    BuildBench bench(t, 1);
    std::array<InputFrame, 1> in{};
    in[0].moveX = 100;
    for (int i = 0; i < 90; ++i) {
        bench.step(in);
    }
    BenchSandbox* sb = bench.world.get<BenchSandbox>(bench.playerEntity(0));
    REQUIRE(sb->arena->world.get<physics::Pose>(sb->rig)->position.x > kSandboxSpawn.x + 1.0f);
    bench.command(0, BenchCommand{BenchCommandKind::Reset});
    bench.step(std::array<InputFrame, 1>{});
    REQUIRE(std::abs(sb->arena->world.get<physics::Pose>(sb->rig)->position.x - kSandboxSpawn.x) < 0.5f);
}

TEST_CASE("bench: the tray shows the common parts first, the rest on a second tab", "[game][bench]") {
    u32 common = 0;
    for (u32 i = 0; i < kPartTypeCount; ++i) {
        common += isCommonPart(static_cast<PartType>(i)) ? 1u : 0u;
    }
    REQUIRE(common == kCommonParts.size()); // listed once each
    REQUIRE(isCommonPart(PartType::Wheel));
    REQUIRE_FALSE(isCommonPart(PartType::Horn));
    BenchPlayer bp{};
    bp.design = starterBlueprint(0);
    const Tuning t = defaultTuning();
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::ShowTray, 1}, t);
    REQUIRE(bp.trayPage == 1);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::ShowTray, 0}, t);
    REQUIRE(bp.trayPage == 0);
    REQUIRE(bp.design.count == starterBlueprint(0).count); // switching tabs edits nothing
}

TEST_CASE("bench: every starter design fits the starting budget and part limit", "[game][bench]") {
    const Tuning t = defaultTuning();
    for (u32 v = 0; v < 4; ++v) {
        const Blueprint bp = starterBlueprint(v);
        REQUIRE(validate(bp, static_cast<u32>(t.maxParts)));
        REQUIRE(totalCost(bp, t) <= t.budget.initial);
    }
}

TEST_CASE("scripted sandbox runs hash the same twice", "[game][bench][determinism]") {
    REQUIRE(runScriptedSandbox(300, 4) == runScriptedSandbox(300, 4));
    REQUIRE(runScriptedSandbox(300, 4) != runScriptedSandbox(301, 4));
}

TEST_CASE("bench sandboxes register the event components too", "[game][bench]") {
    // The arena view asks every arena about Ball; an unregistered type would assert.
    BuildBench bench(defaultTuning(), 1);
    bench.step(std::array<InputFrame, 1>{});
    BenchSandbox* sb = bench.world.get<BenchSandbox>(bench.playerEntity(0));
    REQUIRE_FALSE(sb->arena->world.has<Ball>(sb->rig));
    REQUIRE_FALSE(sb->arena->world.has<KinematicPath>(sb->rig));
}
