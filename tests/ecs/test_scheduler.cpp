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

std::vector<int> gTrace;

void LogInputSystem(World&, const TickContext&) {
    gTrace.push_back(1);
}
void LogPreSimSystem(World&, const TickContext&) {
    gTrace.push_back(2);
}
void LogRulesSystem(World& w, const TickContext&) {
    gTrace.push_back(3);
    // Recorded during the tick; must be applied by the final flush.
    const nuts_bolts::ecs::Entity e = w.Commands().Spawn();
    w.Commands().Add(e, Pos{4.0f, 5.0f});
}
void LogLateRulesSystem(World&, const TickContext&) {
    gTrace.push_back(4);
}
void DoNothingSystem(World&, const TickContext&) {}
void CaptureContextSystem(World&, const TickContext& ctx) {
    gTrace.push_back(static_cast<int>(ctx.tick));
}

} // namespace

TEST_CASE("Scheduler runs phases in order then flushes commands", "[ecs][scheduler]") {
    gTrace.clear();
    World w;
    w.RegisterComponent<Pos>("Pos");
    Scheduler s;
    s.Add(Phase::Rules, "rules", &LogRulesSystem);
    s.Add(Phase::Input, "input", &LogInputSystem);
    s.Add(Phase::PreSim, "presim", &LogPreSimSystem);

    s.Tick(w, TickContext{0, 1.0f / 60.0f, {}});

    REQUIRE(gTrace == std::vector<int>{1, 2, 3});
    int count = 0;
    w.Query<Pos>().Each([&](nuts_bolts::ecs::Entity, Pos& p) {
        REQUIRE(p.x == 4.0f);
        ++count;
    });
    REQUIRE(count == 1);
}

TEST_CASE("Scheduler keeps insertion order within a phase", "[ecs][scheduler]") {
    gTrace.clear();
    World w;
    Scheduler s;
    s.Add(Phase::Rules, "rules2", &LogLateRulesSystem);
    s.Add(Phase::Input, "input", &LogInputSystem);
    s.Add(Phase::Rules, "rules-ctx", &CaptureContextSystem);
    s.Add(Phase::Rules, "noop", &DoNothingSystem);
    s.Tick(w, TickContext{7, 0.5f, {}});
    REQUIRE(gTrace == std::vector<int>{1, 4, 7});
}

TEST_CASE("Scheduler records stats per system", "[ecs][scheduler]") {
    World w;
    Scheduler s;
    s.Add(Phase::Physics, "a", &DoNothingSystem);
    s.Add(Phase::Input, "b", &DoNothingSystem);
    REQUIRE(s.SystemStats().size() == 2);
    s.Tick(w, TickContext{0, 0.1f, {}});
    s.Tick(w, TickContext{1, 0.1f, {}});
    for (const auto& st : s.SystemStats()) {
        REQUIRE(st.lastMs >= 0.0);
        REQUIRE(st.avgMs >= 0.0);
    }
    // Stats stay in execution order: Input before Physics.
    REQUIRE(std::string(s.SystemStats()[0].name) == "b");
    REQUIRE(s.SystemStats()[0].phase == static_cast<u8>(Phase::Input));
    REQUIRE(std::string(s.SystemStats()[1].name) == "a");
}

namespace {
enum class OtherPhase : u8 { First, Second, Count };
int gOrder = 0;
int gFirstAt = -1;
int gSecondAt = -1;
void RunFirstSystem(World&, const TickContext&) {
    gFirstAt = gOrder++;
}
void RunSecondSystem(World&, const TickContext&) {
    gSecondAt = gOrder++;
}
} // namespace

TEST_CASE("Scheduler accepts another World's phase enum", "[ecs][scheduler]") {
    World w;
    Scheduler s;
    s.Add(OtherPhase::Second, "second", &RunSecondSystem);
    s.Add(OtherPhase::First, "first", &RunFirstSystem);
    gOrder = 0;
    s.Tick(w, TickContext{0, 0.0f, {}});
    REQUIRE(gFirstAt == 0);
    REQUIRE(gSecondAt == 1);
    REQUIRE(s.SystemStats()[0].phase == static_cast<u8>(OtherPhase::First));
}

TEST_CASE("Scheduler add validates arguments", "[ecs][scheduler]") {
    ScopedThrowingAsserts guard;
    Scheduler s;
    REQUIRE_THROWS_AS(s.Add(Phase::Count, "x", &DoNothingSystem), AssertFailure);
    REQUIRE_THROWS_AS(s.Add(OtherPhase::Count, "x", &DoNothingSystem), AssertFailure);
    REQUIRE_THROWS_AS(s.Add(Phase::Input, nullptr, &DoNothingSystem), AssertFailure);
    REQUIRE_THROWS_AS(s.Add(Phase::Input, "x", nullptr), AssertFailure);
}

TEST_CASE("Scheduler tick does not allocate after warm-up", "[ecs][scheduler]") {
    World w;
    Scheduler s;
    s.Add(Phase::Input, "noop", &DoNothingSystem);
    s.Add(Phase::Rules, "noop2", &DoNothingSystem);
    s.Tick(w, TickContext{0, 0.1f, {}});
    AllocScope scope;
    s.Tick(w, TickContext{1, 0.1f, {}});
    s.Tick(w, TickContext{2, 0.1f, {}});
    REQUIRE(scope.CountSinceStart() == 0);
}
