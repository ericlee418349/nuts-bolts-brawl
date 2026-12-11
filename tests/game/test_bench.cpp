#include <catch2/catch_test_macros.hpp>

#include "bench/bench.hpp"
#include "event/event_components.hpp"
#include "rig/rig_components.hpp"
#include "sandbox/sandbox_level.hpp"

using namespace prosthetic;
using namespace prosthetic::game;

namespace {

BenchPlayer freshPlayer(const Tuning& t) {
    BenchPlayer bp{};
    bp.budget = t.budget.initial;
    bp.preview = PartType::Wheel;
    bp.mode = BenchMode::Edit;
    return bp;
}

// Presses and releases one control.
void tap(BenchPlayer& bp, InputFrame press, const Tuning& t) {
    applyBenchInput(bp, press, t);
    applyBenchInput(bp, InputFrame{}, t);
}

InputFrame button(u8 mask) {
    InputFrame f{};
    f.buttons = mask;
    return f;
}

InputFrame stick(i8 x, i8 y) {
    InputFrame f{};
    f.moveX = x;
    f.moveY = y;
    return f;
}

} // namespace

TEST_CASE("bench: an action key on an empty socket places the chosen part bound to that key",
          "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    tap(bp, button(actionButton(2)), t);
    REQUIRE(bp.design.count == 1);
    REQUIRE(bp.design.nodes[0].type == PartType::Wheel);
    REQUIRE(bp.design.nodes[0].bind[2] == 1);
    REQUIRE(bp.design.nodes[0].bind[0] == 0);
    REQUIRE(bp.dirty == 1);
    REQUIRE(bp.message == BenchMessage::Placed);
}

TEST_CASE("bench: holding a key does not repeat the edit", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    for (int i = 0; i < 10; ++i) {
        applyBenchInput(bp, button(actionButton(0)), t);
    }
    REQUIRE(bp.design.count == 1);
    REQUIRE(bp.design.nodes[0].bind[0] == 1); // not cycled by the held key
}

TEST_CASE("bench: a key on an existing part cycles its binding; pick removes and refunds", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    tap(bp, button(actionButton(0)), t);
    tap(bp, button(actionButton(0)), t); // wheels are polar: on -> reversed
    REQUIRE(bp.design.nodes[0].bind[0] == -1);
    tap(bp, button(actionButton(1)), t);
    REQUIRE(bp.design.nodes[0].bind[1] == 1);
    REQUIRE(totalCost(bp.design, t) > 0.0f);
    tap(bp, button(kButtonPick), t);
    REQUIRE(bp.design.count == 0);
    REQUIRE(totalCost(bp.design, t) == 0.0f);
}

TEST_CASE("bench: the cursor walks the sockets and wraps", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    tap(bp, stick(-100, 0), t);
    REQUIRE(bp.cursor == kCoreSockets - 1);
    tap(bp, stick(100, 0), t);
    REQUIRE(bp.cursor == 0);
    tap(bp, stick(100, 0), t);
    tap(bp, button(actionButton(0)), t);
    REQUIRE(bp.design.nodes[0].socket == 1);
}

TEST_CASE("bench: up cycles the part type, jump replaces the part under the cursor", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    tap(bp, button(actionButton(0)), t);
    tap(bp, stick(0, 100), t);
    REQUIRE(bp.preview == PartType::Piston);
    tap(bp, button(kButtonJump), t);
    REQUIRE(bp.design.count == 1);
    REQUIRE(bp.design.nodes[0].type == PartType::Piston);
    REQUIRE(bp.message == BenchMessage::Replaced);
}

TEST_CASE("bench: an edit over budget is refused and leaves the design as it was", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    bp.budget = partStats(t, PartType::Wheel).cost; // room for exactly one wheel
    tap(bp, button(actionButton(0)), t);
    tap(bp, stick(100, 0), t);
    const Blueprint before = bp.design;
    tap(bp, button(actionButton(0)), t);
    REQUIRE(bp.design.count == before.count);
    REQUIRE(bp.message == BenchMessage::OverBudget);
}

TEST_CASE("bench: down switches between building and driving; driving ignores edit keys", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    tap(bp, stick(0, -100), t);
    REQUIRE(bp.mode == BenchMode::Drive);
    tap(bp, button(actionButton(0)), t);
    REQUIRE(bp.design.count == 0);
    tap(bp, stick(0, -100), t);
    REQUIRE(bp.mode == BenchMode::Edit);
}

TEST_CASE("bench commands: pick a socket, pick a part, toggle its keys, remove it", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::SelectSocket, 2}, t);
    REQUIRE(bp.cursor == 2);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::ChoosePart, static_cast<u8>(PartType::Wheel)}, t);
    REQUIRE(bp.design.count == 1);
    REQUIRE(bp.design.nodes[0].socket == 2);
    REQUIRE(bp.design.nodes[0].bind[0] == 1); // wheels drive on key 1
    REQUIRE(bp.message == BenchMessage::Placed);
    // The part's sockets come after its own in the list, so the cursor still points at it.
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::ChoosePart, static_cast<u8>(PartType::Piston)}, t);
    REQUIRE(bp.design.count == 1);
    REQUIRE(bp.design.nodes[0].type == PartType::Piston);
    REQUIRE(bp.message == BenchMessage::Replaced);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::CycleKey, 3}, t);
    REQUIRE(bp.design.nodes[0].bind[3] == 1);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::Remove, 2}, t);
    REQUIRE(bp.design.count == 0);
    REQUIRE(bp.message == BenchMessage::Removed);
    REQUIRE(bp.cursor == 0);
}

TEST_CASE("bench commands: out-of-range arguments and edits while driving change nothing", "[game][bench]") {
    const Tuning t = defaultTuning();
    BenchPlayer bp = freshPlayer(t);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::SelectSocket, 200}, t);
    REQUIRE(bp.cursor == 0);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::ChoosePart, static_cast<u8>(kPartTypeCount)}, t);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::CycleKey, 0}, t); // no part there
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::Remove, 0}, t);
    REQUIRE(bp.design.count == 0);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::ToggleDrive}, t);
    REQUIRE(bp.mode == BenchMode::Drive);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::ChoosePart, static_cast<u8>(PartType::Wheel)}, t);
    REQUIRE(bp.design.count == 0);
    applyBenchCommand(bp, BenchCommand{BenchCommandKind::ToggleDrive}, t);
    REQUIRE(bp.mode == BenchMode::Edit);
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

TEST_CASE("bench: editing rebuilds the test rig; driving moves it", "[game][bench]") {
    const Tuning t = defaultTuning();
    BuildBench bench(t, 1);
    std::array<InputFrame, 1> in{};
    bench.step(in); // first tick builds the empty rig
    BenchSandbox* sb = bench.world.get<BenchSandbox>(bench.playerEntity(0));
    const ecs::Entity first = sb->rig;
    REQUIRE(sb->arena->world.alive(first));

    in[0] = button(actionButton(0));
    bench.step(in); // places a wheel and respawns the rig with it
    REQUIRE(sb->rig != first);
    REQUIRE_FALSE(sb->arena->world.alive(first));
    REQUIRE(sb->arena->world.get<RigDesign>(sb->rig)->blueprint.count == 1);

    in[0] = stick(0, -100);
    bench.step(in); // drive
    const f32 x0 = sb->arena->world.get<physics::Pose>(sb->rig)->position.x;
    in[0] = stick(100, -100);
    for (int i = 0; i < 90; ++i) {
        bench.step(in);
    }
    REQUIRE(sb->arena->world.get<physics::Pose>(sb->rig)->position.x > x0 + 1.0f);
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
