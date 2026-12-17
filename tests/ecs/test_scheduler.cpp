#include <catch2/catch_test_macros.hpp>

#include <vector>

#include "alloc_counter.hpp"
#include "assert_capture.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"
#include "test_components.hpp"

using nuts_bolts::u8;
using nuts_bolts::ecs::Phase;
using nuts_bolts::ecs::Scheduler;
using nuts_bolts::ecs::TickContext;
using nuts_bolts::ecs::World;
using nuts_bolts::test::AllocScope;
using nuts_bolts::test::AssertFailure;
using nuts_bolts::test::Pos;
using nuts_bolts::test::ScopedThrowingAsserts;

namespace {

std::vector<int> trace;

void logInputSystem(World&, const TickContext&) {
    trace.push_back(1);
}
void logPreSimSystem(World&, const TickContext&) {
    trace.push_back(2);
}
void logRulesSystem(World& w, const TickContext&) {
    trace.push_back(3);
    // Recorded during the tick; must be applied by the final flush.
    const nuts_bolts::ecs::Entity e = w.commands().spawn();
    w.commands().add(e, Pos{4.0f, 5.0f});
}
void logLateRulesSystem(World&, const TickContext&) {
    trace.push_back(4);
}
void doNothingSystem(World&, const TickContext&) {}
void captureContextSystem(World&, const TickContext& ctx) {
    trace.push_back(static_cast<int>(ctx.tick));
}

} // namespace

TEST_CASE("Scheduler runs phases in order then flushes commands", "[ecs][scheduler]") {
    trace.clear();
    World w;
    w.registerComponent<Pos>("Pos");
    Scheduler s;
    s.add(Phase::Rules, "rules", &logRulesSystem);
    s.add(Phase::Input, "input", &logInputSystem);
    s.add(Phase::PreSim, "presim", &logPreSimSystem);

    s.tick(w, TickContext{0, 1.0f / 60.0f, {}});

    REQUIRE(trace == std::vector<int>{1, 2, 3});
    int count = 0;
    w.query<Pos>().each([&](nuts_bolts::ecs::Entity, Pos& p) {
        REQUIRE(p.x == 4.0f);
        ++count;
    });
    REQUIRE(count == 1);
}

TEST_CASE("Scheduler keeps insertion order within a phase", "[ecs][scheduler]") {
    trace.clear();
    World w;
    Scheduler s;
    s.add(Phase::Rules, "rules2", &logLateRulesSystem);
    s.add(Phase::Input, "input", &logInputSystem);
    s.add(Phase::Rules, "rules-ctx", &captureContextSystem);
    s.add(Phase::Rules, "noop", &doNothingSystem);
    s.tick(w, TickContext{7, 0.5f, {}});
    REQUIRE(trace == std::vector<int>{1, 4, 7});
}

TEST_CASE("Scheduler records stats per system", "[ecs][scheduler]") {
    World w;
    Scheduler s;
    s.add(Phase::Physics, "a", &doNothingSystem);
    s.add(Phase::Input, "b", &doNothingSystem);
    REQUIRE(s.systemStats().size() == 2);
    s.tick(w, TickContext{0, 0.1f, {}});
    s.tick(w, TickContext{1, 0.1f, {}});
    for (const auto& st : s.systemStats()) {
        REQUIRE(st.lastMs >= 0.0);
        REQUIRE(st.avgMs >= 0.0);
    }
    // Stats stay in execution order: Input before Physics.
    REQUIRE(std::string(s.systemStats()[0].name) == "b");
    REQUIRE(s.systemStats()[0].phase == static_cast<u8>(Phase::Input));
    REQUIRE(std::string(s.systemStats()[1].name) == "a");
}

namespace {
enum class OtherPhase : u8 { First, Second, Count };
int gOrder = 0;
int gFirstAt = -1;
int gSecondAt = -1;
void runFirstSystem(World&, const TickContext&) {
    gFirstAt = gOrder++;
}
void runSecondSystem(World&, const TickContext&) {
    gSecondAt = gOrder++;
}
} // namespace

TEST_CASE("Scheduler accepts another World's phase enum", "[ecs][scheduler]") {
    World w;
    Scheduler s;
    s.add(OtherPhase::Second, "second", &runSecondSystem);
    s.add(OtherPhase::First, "first", &runFirstSystem);
    gOrder = 0;
    s.tick(w, TickContext{0, 0.0f, {}});
    REQUIRE(gFirstAt == 0);
    REQUIRE(gSecondAt == 1);
    REQUIRE(s.systemStats()[0].phase == static_cast<u8>(OtherPhase::First));
}

TEST_CASE("Scheduler add validates arguments", "[ecs][scheduler]") {
    ScopedThrowingAsserts guard;
    Scheduler s;
    REQUIRE_THROWS_AS(s.add(Phase::Count, "x", &doNothingSystem), AssertFailure);
    REQUIRE_THROWS_AS(s.add(OtherPhase::Count, "x", &doNothingSystem), AssertFailure);
    REQUIRE_THROWS_AS(s.add(Phase::Input, nullptr, &doNothingSystem), AssertFailure);
    REQUIRE_THROWS_AS(s.add(Phase::Input, "x", nullptr), AssertFailure);
}

TEST_CASE("Scheduler tick does not allocate after warm-up", "[ecs][scheduler]") {
    World w;
    Scheduler s;
    s.add(Phase::Input, "noop", &doNothingSystem);
    s.add(Phase::Rules, "noop2", &doNothingSystem);
    s.tick(w, TickContext{0, 0.1f, {}});
    AllocScope scope;
    s.tick(w, TickContext{1, 0.1f, {}});
    s.tick(w, TickContext{2, 0.1f, {}});
    REQUIRE(scope.countSinceStart() == 0);
}
