#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include "Bench/BuildBench.hpp"
#include "Blueprint/StarterBlueprint.hpp"
#include "Contest/ContestComponents.hpp"
#include "Rig/RigComponents.hpp"
#include "Sandbox/SandboxLevel.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

BenchPlayer MakeBenchPlayer(const Tuning& t) {
    BenchPlayer bp{};
    bp.budget = t.budget.initial;
    bp.preview = PartType::Wheel;
    return bp;
}

BenchCommand MakePickCommand(PartType type) {
    return BenchCommand{BenchCommandType::ChoosePart, static_cast<u8>(type)};
}

BenchCommand MakeSocketCommand(u8 index) {
    return BenchCommand{BenchCommandType::SelectSocket, index};
}

} // namespace

TEST_CASE("bench commands: pick a socket, pick a part, toggle its keys, remove it", "[game][bench]") {
    const Tuning t = CreateDefaultTuning();
    BenchPlayer bp = MakeBenchPlayer(t);
    ApplyBenchCommand(bp, MakeSocketCommand(2), t);
    REQUIRE(bp.cursor == 2);
    REQUIRE(bp.hasSelection == 1);
    ApplyBenchCommand(bp, MakePickCommand(PartType::Wheel), t);
    REQUIRE(bp.design.count == 1);
    REQUIRE(bp.design.nodes[0].socket == 2);
    REQUIRE(bp.design.nodes[0].bind[0] == 1); // wheels drive on key 1
    REQUIRE(bp.message == BenchMessage::Placed);
    // The part's sockets come after its own in the list, so the cursor still points at it.
    ApplyBenchCommand(bp, MakePickCommand(PartType::Piston), t);
    REQUIRE(bp.design.count == 1);
    REQUIRE(bp.design.nodes[0].type == PartType::Piston);
    REQUIRE(bp.message == BenchMessage::Replaced);
    ApplyBenchCommand(bp, BenchCommand{BenchCommandType::CycleKey, 3}, t);
    REQUIRE(bp.design.nodes[0].bind[3] == 1);
    ApplyBenchCommand(bp, BenchCommand{BenchCommandType::Remove, 2}, t);
    REQUIRE(bp.design.count == 0);
    REQUIRE(bp.message == BenchMessage::Removed);
    REQUIRE(bp.cursor == 2); // the emptied socket stays chosen
    REQUIRE(bp.hasSelection == 1);
}

TEST_CASE("bench: a part with no socket chosen asks for a socket first", "[game][bench]") {
    const Tuning t = CreateDefaultTuning();
    BenchPlayer bp = MakeBenchPlayer(t);
    ApplyBenchCommand(bp, MakePickCommand(PartType::Wheel), t);
    REQUIRE(bp.design.count == 0);
    REQUIRE(bp.message == BenchMessage::PickSocketFirst);
    ApplyBenchCommand(bp, BenchCommand{BenchCommandType::CycleKey, 0}, t);
    REQUIRE(bp.design.count == 0);
}

TEST_CASE("bench step follows the selection", "[game][bench]") {
    const Tuning t = CreateDefaultTuning();
    BenchPlayer bp = MakeBenchPlayer(t);
    REQUIRE(GetBenchStep(bp) == 1);
    ApplyBenchCommand(bp, MakeSocketCommand(0), t);
    REQUIRE(GetBenchStep(bp) == 2);
    ApplyBenchCommand(bp, MakePickCommand(PartType::Arm), t);
    REQUIRE(GetBenchStep(bp) == 3);
    ApplyBenchCommand(bp, BenchCommand{BenchCommandType::Remove, 0}, t);
    REQUIRE(GetBenchStep(bp) == 2);
}

TEST_CASE("bench: an edit over budget is refused and leaves the design as it was", "[game][bench]") {
    const Tuning t = CreateDefaultTuning();
    BenchPlayer bp = MakeBenchPlayer(t);
    bp.budget = GetPartStats(t, PartType::Wheel).cost; // room for exactly one wheel
    ApplyBenchCommand(bp, MakeSocketCommand(0), t);
    ApplyBenchCommand(bp, MakePickCommand(PartType::Wheel), t);
    ApplyBenchCommand(bp, MakeSocketCommand(1), t);
    const Blueprint before = bp.design;
    ApplyBenchCommand(bp, MakePickCommand(PartType::Wheel), t);
    REQUIRE(bp.design.count == before.count);
    REQUIRE(bp.message == BenchMessage::OverBudget);
}

TEST_CASE("bench commands: out-of-range arguments change nothing", "[game][bench]") {
    const Tuning t = CreateDefaultTuning();
    BenchPlayer bp = MakeBenchPlayer(t);
    ApplyBenchCommand(bp, MakeSocketCommand(200), t);
    REQUIRE(bp.hasSelection == 0);
    ApplyBenchCommand(bp, MakeSocketCommand(0), t);
    ApplyBenchCommand(bp, BenchCommand{BenchCommandType::ChoosePart, static_cast<u8>(PART_TYPE_COUNT)}, t);
    ApplyBenchCommand(bp, BenchCommand{BenchCommandType::CycleKey, 0}, t); // no part there
    ApplyBenchCommand(bp, BenchCommand{BenchCommandType::CycleKey, 9}, t);
    ApplyBenchCommand(bp, BenchCommand{BenchCommandType::Remove, 0}, t);
    ApplyBenchCommand(bp, BenchCommand{BenchCommandType::Remove, 200}, t);
    REQUIRE(bp.design.count == 0);
}

TEST_CASE("bench commands: a new part takes the first key no part uses", "[game][bench]") {
    Blueprint b;
    REQUIRE(SuggestKey(b, PartType::Wheel) == 0);
    REQUIRE(SuggestKey(b, PartType::Piston) == 1);
    i32 n = NO_NODE;
    REQUIRE(AddPart(b, CORE_PARENT, 0, PartType::Piston, &n) == EditResult::Ok);
    b.nodes[static_cast<u32>(n)].bind[1] = 1;
    REQUIRE(SuggestKey(b, PartType::Piston) == 2);
    b.nodes[static_cast<u32>(n)].bind[2] = -1;
    b.nodes[static_cast<u32>(n)].bind[3] = 1;
    REQUIRE(SuggestKey(b, PartType::Piston) == 1); // all taken: key 2 again
    REQUIRE(SuggestKey(b, PartType::Wheel) == 0);
}

TEST_CASE("bench: the test rig drives without switching modes", "[game][bench]") {
    const Tuning t = CreateDefaultTuning();
    BuildBench bench(t, 1);
    std::array<InputFrame, 1> in{};
    bench.Step(in); // first tick builds the empty rig
    BenchSandbox* sb = bench.world.Get<BenchSandbox>(bench.GetPlayerEntity(0));
    const ecs::Entity first = sb->rig;
    REQUIRE(sb->arena->world.IsAlive(first));

    bench.PushCommand(0, MakeSocketCommand(5));
    bench.PushCommand(0, MakePickCommand(PartType::Wheel));
    bench.Step(in); // respawns the rig with the wheel
    REQUIRE(sb->rig != first);
    REQUIRE_FALSE(sb->arena->world.IsAlive(first));
    REQUIRE(sb->arena->world.Get<RigDesign>(sb->rig)->blueprint.count == 1);

    const f32 x0 = sb->arena->world.Get<physics::Pose>(sb->rig)->position.x;
    in[0].moveX = 100;
    in[0].buttons = GetActionButton(0);
    for (int i = 0; i < 90; ++i) {
        bench.Step(in);
    }
    REQUIRE(sb->arena->world.Get<physics::Pose>(sb->rig)->position.x > x0 + 1.0f);
}

TEST_CASE("reset puts the test rig back at the start", "[game][bench]") {
    const Tuning t = CreateDefaultTuning();
    BuildBench bench(t, 1);
    std::array<InputFrame, 1> in{};
    in[0].moveX = 100;
    for (int i = 0; i < 90; ++i) {
        bench.Step(in);
    }
    BenchSandbox* sb = bench.world.Get<BenchSandbox>(bench.GetPlayerEntity(0));
    REQUIRE(sb->arena->world.Get<physics::Pose>(sb->rig)->position.x > SANDBOX_SPAWN.x + 1.0f);
    bench.PushCommand(0, BenchCommand{BenchCommandType::Reset});
    bench.Step(std::array<InputFrame, 1>{});
    REQUIRE(std::abs(sb->arena->world.Get<physics::Pose>(sb->rig)->position.x - SANDBOX_SPAWN.x) < 0.5f);
}

TEST_CASE("bench: the tray shows the common parts first, the rest on a second tab", "[game][bench]") {
    u32 common = 0;
    for (u32 i = 0; i < PART_TYPE_COUNT; ++i) {
        common += IsCommonPart(static_cast<PartType>(i)) ? 1u : 0u;
    }
    REQUIRE(common == COMMON_PARTS.size()); // listed once each
    REQUIRE(IsCommonPart(PartType::Wheel));
    REQUIRE_FALSE(IsCommonPart(PartType::Horn));
    BenchPlayer bp{};
    bp.design = CreateStarterBlueprint(0);
    const Tuning t = CreateDefaultTuning();
    ApplyBenchCommand(bp, BenchCommand{BenchCommandType::ShowTray, 1}, t);
    REQUIRE(bp.trayPage == 1);
    ApplyBenchCommand(bp, BenchCommand{BenchCommandType::ShowTray, 0}, t);
    REQUIRE(bp.trayPage == 0);
    REQUIRE(bp.design.count == CreateStarterBlueprint(0).count); // switching tabs edits nothing
}

TEST_CASE("bench: every starter design fits the starting budget and part limit", "[game][bench]") {
    const Tuning t = CreateDefaultTuning();
    for (u32 v = 0; v < 4; ++v) {
        const Blueprint bp = CreateStarterBlueprint(v);
        REQUIRE(IsValidBlueprint(bp, static_cast<u32>(t.maxParts)));
        REQUIRE(ComputeTotalCost(bp, t) <= t.budget.initial);
    }
}

TEST_CASE("scripted sandbox runs hash the same twice", "[game][bench][determinism]") {
    REQUIRE(RunScriptedSandbox(300, 4) == RunScriptedSandbox(300, 4));
    REQUIRE(RunScriptedSandbox(300, 4) != RunScriptedSandbox(301, 4));
}

TEST_CASE("bench sandboxes register the contest components too", "[game][bench]") {
    // The arena view asks every arena about Ball; an unregistered type would assert.
    BuildBench bench(CreateDefaultTuning(), 1);
    bench.Step(std::array<InputFrame, 1>{});
    BenchSandbox* sb = bench.world.Get<BenchSandbox>(bench.GetPlayerEntity(0));
    REQUIRE_FALSE(sb->arena->world.Has<Ball>(sb->rig));
    REQUIRE_FALSE(sb->arena->world.Has<KinematicPath>(sb->rig));
}
