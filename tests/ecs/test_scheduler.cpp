#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "alloc_counter.hpp"
#include "assert_capture.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "test_components.hpp"

using po::ecs::Phase;
using po::ecs::Scheduler;
using po::ecs::TickContext;
using po::ecs::World;
using po::test::AllocScope;
using po::test::AssertFailure;
using po::test::Pos;
using po::test::ScopedThrowingAsserts;

namespace {

std::vector<int> trace;

void sysInput(World&, const TickContext&) {
    trace.push_back(1);
}
void sysPreSim(World&, const TickContext&) {
    trace.push_back(2);
}
void sysRules(World& w, const TickContext&) {
    trace.push_back(3);
    // Recorded during the tick; must be applied by the final flush.
    const po::ecs::Entity e = w.commands().spawn();
    w.commands().add(e, Pos{4.0f, 5.0f});
}
void sysRules2(World&, const TickContext&) {
    trace.push_back(4);
}
void sysNoop(World&, const TickContext&) {}
void sysCtx(World&, const TickContext& ctx) {
    trace.push_back(static_cast<int>(ctx.tick));
}

} // namespace

TEST_CASE("Scheduler runs phases in order then flushes commands", "[ecs][scheduler]") {
    trace.clear();
    World w;
    w.registerComponent<Pos>("Pos");
    Scheduler s;
    s.add(Phase::Rules, "rules", &sysRules);
    s.add(Phase::Input, "input", &sysInput);
    s.add(Phase::PreSim, "presim", &sysPreSim);

    s.tick(w, TickContext{0, 1.0f / 60.0f, {}});

    REQUIRE(trace == std::vector<int>{1, 2, 3});
    int count = 0;
    w.query<Pos>().each([&](po::ecs::Entity, Pos& p) {
        REQUIRE(p.x == 4.0f);
        ++count;
    });
    REQUIRE(count == 1);
}

TEST_CASE("Scheduler keeps insertion order within a phase", "[ecs][scheduler]") {
    trace.clear();
    World w;
    Scheduler s;
    s.add(Phase::Rules, "rules2", &sysRules2);
    s.add(Phase::Input, "input", &sysInput);
    s.add(Phase::Rules, "rules-ctx", &sysCtx);
    s.add(Phase::Rules, "noop", &sysNoop);
    s.tick(w, TickContext{7, 0.5f, {}});
    REQUIRE(trace == std::vector<int>{1, 4, 7});
}

TEST_CASE("Scheduler records stats per system", "[ecs][scheduler]") {
    World w;
    Scheduler s;
    s.add(Phase::Physics, "a", &sysNoop);
    s.add(Phase::Input, "b", &sysNoop);
    REQUIRE(s.stats().size() == 2);
    s.tick(w, TickContext{0, 0.1f, {}});
    s.tick(w, TickContext{1, 0.1f, {}});
    for (const auto& st : s.stats()) {
        REQUIRE(st.lastMs >= 0.0);
        REQUIRE(st.avgMs >= 0.0);
    }
    // Stats stay in execution order: Input before Physics.
    REQUIRE(std::string(s.stats()[0].name) == "b");
    REQUIRE(s.stats()[0].phase == Phase::Input);
    REQUIRE(std::string(s.stats()[1].name) == "a");
}

TEST_CASE("Scheduler add validates arguments", "[ecs][scheduler]") {
    ScopedThrowingAsserts guard;
    Scheduler s;
    REQUIRE_THROWS_AS(s.add(Phase::Count, "x", &sysNoop), AssertFailure);
    REQUIRE_THROWS_AS(s.add(Phase::Input, nullptr, &sysNoop), AssertFailure);
    REQUIRE_THROWS_AS(s.add(Phase::Input, "x", nullptr), AssertFailure);
}

TEST_CASE("Scheduler tick does not allocate after warm-up", "[ecs][scheduler]") {
    World w;
    Scheduler s;
    s.add(Phase::Input, "noop", &sysNoop);
    s.add(Phase::Rules, "noop2", &sysNoop);
    s.tick(w, TickContext{0, 0.1f, {}});
    AllocScope scope;
    s.tick(w, TickContext{1, 0.1f, {}});
    s.tick(w, TickContext{2, 0.1f, {}});
    REQUIRE(scope.count() == 0);
}
