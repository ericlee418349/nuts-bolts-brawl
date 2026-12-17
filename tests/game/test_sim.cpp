#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "arena/replay_arena.hpp"
#include "batch/balance.hpp"
#include "batch/random_blueprint.hpp"
#include "batch/trial.hpp"
#include "blueprint/archetypes.hpp"
#include "core/rng.hpp"
#include "parts/part_catalog.hpp"
#include "replay/input_log.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

std::string ReadAsset(const char* name) {
    std::ifstream in(std::string(NUTS_BOLTS_TEST_ASSET_DIR "/") + name);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

bool HasLocomotion(const Blueprint& bp) {
    for (u32 i = 0; i < bp.count; ++i) {
        const PartNode& n = bp.nodes[i];
        if ((n.type == PartType::Wheel || n.type == PartType::Arm) && HasBinding(n)) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("archetypes: the built-in library matches assets/archetypes.json", "[game][sim]") {
    std::vector<Archetype> fromFile;
    std::string error;
    REQUIRE(ParseArchetypes(ReadAsset(ARCHETYPES_FILE), fromFile, error));
    const std::vector<Archetype> builtin = CreateBuiltinArchetypes();
    REQUIRE(fromFile.size() == builtin.size());
    for (std::size_t i = 0; i < builtin.size(); ++i) {
        INFO(builtin[i].name);
        REQUIRE(fromFile[i].name == builtin[i].name);
        REQUIRE(fromFile[i].kind == builtin[i].kind);
        REQUIRE(std::memcmp(&fromFile[i].blueprint, &builtin[i].blueprint, sizeof(Blueprint)) == 0);
    }
}

TEST_CASE("archetypes: eleven legal rigs within budget, every style and both baselines", "[game][sim]") {
    const Tuning t = CreateDefaultTuning();
    const std::vector<Archetype> all = CreateBuiltinArchetypes();
    REQUIRE(all.size() == 11);
    std::set<std::string> types;
    for (const Archetype& a : all) {
        INFO(a.name);
        REQUIRE(IsValidBlueprint(a.blueprint, MAX_PARTS));
        REQUIRE(ComputeTotalCost(a.blueprint, t) <= t.budget.initial);
        types.insert(a.kind);
    }
    REQUIRE(types.size() == 10); // nine styles and "baseline"
    REQUIRE(all[9].name == "core-only");
    REQUIRE(all[9].blueprint.count == 0);
    for (u32 i = 0; i < all[10].blueprint.count; ++i) {
        const PartNode& n = all[10].blueprint.nodes[i];
        REQUIRE(n.bind[1] == 0);
        REQUIRE(n.bind[2] == 0);
        REQUIRE(n.bind[3] == 0);
    }
}

TEST_CASE("archetypes: broken files name the rig and the part", "[game][sim]") {
    std::vector<Archetype> out;
    std::string error;
    REQUIRE_FALSE(ParseArchetypes(
        R"({"archetypes":[{"name":"x","parts":[{"type":"wheeel","parent":-1,"socket":5}]}]})", out, error));
    REQUIRE(error.find("x part 0") != std::string::npos);
    REQUIRE_FALSE(ParseArchetypes(
        R"({"archetypes":[{"name":"y","parts":[{"type":"arm","parent":-1,"socket":1},{"type":"arm","parent":3,"socket":0}]}]})",
        out, error));
    REQUIRE(error.find("y part 1") != std::string::npos);
    REQUIRE_FALSE(ParseArchetypes(
        R"({"archetypes":[{"name":"z","parts":[{"type":"arm","parent":-1,"socket":1},{"type":"wheel","parent":-1,"socket":1}]}]})",
        out, error));
    REQUIRE(error.find("taken") != std::string::npos);
    REQUIRE_FALSE(ParseArchetypes(
        R"({"archetypes":[{"name":"w","parts":[{"type":"arm","parent":-1,"socket":1,"bind":[2,0,0,0]}]}]})",
        out, error));
    REQUIRE_FALSE(ParseArchetypes("[1,2]", out, error));
    REQUIRE_FALSE(ParseArchetypes("not json", out, error));
    REQUIRE(out.empty());
}

TEST_CASE("random blueprints: always legal and within budget", "[game][sim]") {
    const Tuning t = CreateDefaultTuning();
    for (const BlueprintStyle style : {BlueprintStyle::Wild, BlueprintStyle::Sensible}) {
        u32 nonEmpty = 0;
        for (u64 seed = 1; seed <= 2000; ++seed) {
            Pcg32 rng(seed, 3);
            const Blueprint bp = CreateRandomBlueprint(rng, style, t);
            INFO("seed " << seed);
            REQUIRE(IsValidBlueprint(bp, MAX_PARTS));
            REQUIRE(ComputeTotalCost(bp, t) <= t.budget.initial + 1e-4f);
            nonEmpty += bp.count > 0 ? 1u : 0u;
        }
        REQUIRE(nonEmpty > 1500);
    }
}

TEST_CASE("random blueprints: sensible ones can move and use their keys", "[game][sim]") {
    const Tuning t = CreateDefaultTuning();
    for (u64 seed = 1; seed <= 500; ++seed) {
        Pcg32 rng(seed, 3);
        const Blueprint bp = CreateRandomBlueprint(rng, BlueprintStyle::Sensible, t);
        INFO("seed " << seed);
        REQUIRE(HasLocomotion(bp));
        for (u32 i = 0; i < bp.count; ++i) {
            if (IsActuated(bp.nodes[i].type)) {
                REQUIRE(HasBinding(bp.nodes[i]));
            }
        }
        for (u32 k = 0; k < ACTION_BUTTON_COUNT; ++k) {
            u32 n = 0;
            for (u32 i = 0; i < bp.count; ++i) {
                n += bp.nodes[i].bind[k] != 0 ? 1u : 0u;
            }
            REQUIRE(n <= 3);
        }
    }
}

TEST_CASE("random blueprints: no budget, no parts", "[game][sim]") {
    Tuning t = CreateDefaultTuning();
    t.budget.initial = 0.5f;
    Pcg32 rng(9, 3);
    REQUIRE(CreateRandomBlueprint(rng, BlueprintStyle::Wild, t).count == 0);
    REQUIRE(CreateRandomBlueprint(rng, BlueprintStyle::Sensible, t).count == 0);
}

TEST_CASE("random blueprints: the same seed gives the same design", "[game][sim]") {
    const Tuning t = CreateDefaultTuning();
    Pcg32 a(42, 3);
    Pcg32 b(42, 3);
    const Blueprint x = CreateRandomBlueprint(a, BlueprintStyle::Wild, t);
    const Blueprint y = CreateRandomBlueprint(b, BlueprintStyle::Wild, t);
    REQUIRE(std::memcmp(&x, &y, sizeof(Blueprint)) == 0);
}

namespace {

TrialSpec MakeArchetypeTrial(ContestType contest, u64 seed, f32 seconds) {
    const std::vector<Archetype> lib = CreateBuiltinArchetypes();
    TrialSpec spec;
    spec.contest = contest;
    spec.seed = seed;
    spec.seconds = seconds;
    for (u32 p = 0; p < MAX_CONTESTANTS; ++p) {
        const u32 id = (p * 3 + static_cast<u32>(seed)) % static_cast<u32>(lib.size());
        spec.designs[p] = lib[id].blueprint;
        spec.designIds[p] = static_cast<i16>(id);
        spec.botTypes[p] = BotType::Utility;
    }
    return spec;
}

} // namespace

TEST_CASE("trials: the same spec gives the same result", "[game][sim]") {
    const Tuning t = CreateDefaultTuning();
    for (const ContestType contest : {ContestType::Bridge, ContestType::Ring, ContestType::Heist}) {
        const TrialSpec spec = MakeArchetypeTrial(contest, 3, 12.0f);
        const TrialResult a = RunTrial(t, spec);
        const TrialResult b = RunTrial(t, spec);
        INFO(CONTEST_KEYS[static_cast<u32>(contest)]);
        REQUIRE(a.ticks == b.ticks);
        REQUIRE(a.hash == b.hash);
        REQUIRE(a.ticks <= static_cast<u64>(12.0f * t.physics.tickHz));
        // Ties share the better place (1, 1, 3, 3), so a seat's place is one more than the
        // number of seats ahead of it.
        for (u32 p = 0; p < MAX_CONTESTANTS; ++p) {
            u32 ahead = 0;
            for (u32 q = 0; q < MAX_CONTESTANTS; ++q) {
                ahead += a.seats[q].finishPlace < a.seats[p].finishPlace ? 1u : 0u;
            }
            REQUIRE(a.seats[p].finishPlace == ahead + 1);
            REQUIRE(a.seats[p].stuckFraction >= 0.0f);
            REQUIRE(a.seats[p].stuckFraction <= 1.0f);
        }
    }
}

TEST_CASE("trials: core-only rigs and random designs run to the limit", "[game][sim]") {
    const Tuning t = CreateDefaultTuning();
    TrialSpec spec;
    spec.suite = TrialSuite::Random;
    spec.seconds = 10.0f;
    Pcg32 rng(5, 3);
    for (u32 p = 0; p < MAX_CONTESTANTS; ++p) {
        spec.designs[p] = p == 0 ? Blueprint{} : CreateRandomBlueprint(rng, BlueprintStyle::Wild, t);
        spec.designIds[p] = p == 0 ? i16{8} : RANDOM_WILD;
        spec.botTypes[p] = p % 2 == 0 ? BotType::Utility : BotType::Masher;
    }
    const TrialResult r = RunTrial(t, spec);
    REQUIRE(r.ticks == static_cast<u64>(10.0f * t.physics.tickHz));
    const std::vector<std::string> names{"a", "b", "c", "d", "e", "f", "g", "h", "core-only"};
    const std::string line = FormatTrialJson(spec, r, names);
    REQUIRE(line.find("\"suite\":\"random\"") != std::string::npos);
    REQUIRE(line.find("\"design\":\"core-only\"") != std::string::npos);
    REQUIRE(line.find("\"design\":\"random-wild\"") != std::string::npos);
    REQUIRE(line.find('\n') == std::string::npos);
}

TEST_CASE("trials: a recorded trial verifies as a replay", "[game][sim]") {
    const Tuning t = CreateDefaultTuning();
    const TrialSpec spec = MakeArchetypeTrial(ContestType::Bridge, 4, 8.0f);
    InputLog log;
    const TrialResult r = RunTrial(t, spec, &log);
    REQUIRE(log.isTruncated == 0);
    const ReplayCheck check = VerifyInputLog(log);
    REQUIRE(check.firstMismatch == NO_MISMATCH);
    REQUIRE(check.finalHash == r.hash);
}

TEST_CASE("balance: metrics match a hand count", "[game][sim]") {
    const Tuning t = CreateDefaultTuning();
    const std::vector<std::string> lines{
        // floor: 1 of 4 finished
        R"({"suite":"floor","event":"bridge","seconds":30,"seats":[{"finished":true},{"finished":false},{"finished":false},{"finished":false}]})",
        // random: wild 1/2 playable, sensible 2/2
        R"({"suite":"random","event":"bridge","seconds":10,"seats":[{"design":"random-wild","distance10s":6},{"design":"random-wild","distance10s":1},{"design":"random-sensible","distance10s":5},{"design":"random-sensible","distance10s":9}]})",
        // skill: Utility wins once, Masher once
        R"({"suite":"skill","event":"ring","seconds":60,"seats":[{"bot":"utility","place":1},{"bot":"utility","place":2},{"bot":"masher","place":3},{"bot":"masher","place":4}]})",
        R"({"suite":"skill","event":"ring","seconds":60,"seats":[{"bot":"utility","place":3},{"bot":"utility","place":2},{"bot":"masher","place":1},{"bot":"masher","place":4}]})",
        // archetypes, bridge, two trials of 60 s; a wins both
        R"({"suite":"archetypes","event":"bridge","seconds":60,"seats":[{"design":"a","place":1,"stuck":0.1,"breaksPerMinute":2,"parts":[2,0,0,0,0,0,0,0]},{"design":"b","place":2,"stuck":0.2,"breaksPerMinute":2},{"design":"c","place":3,"stuck":0.3,"breaksPerMinute":2},{"design":"d","place":4,"stuck":0.4,"breaksPerMinute":2}]})",
        R"({"suite":"archetypes","event":"bridge","seconds":60,"seats":[{"design":"a","place":1,"stuck":0.1,"breaksPerMinute":4,"parts":[0,2,0,0,0,0,0,0]},{"design":"b","place":2,"stuck":0.2,"breaksPerMinute":4},{"design":"c","place":3,"stuck":0.3,"breaksPerMinute":4},{"design":"core-only","place":4,"stuck":0.4,"breaksPerMinute":4}]})",
        // match: the round-1 leader (p0) loses; spread 6 of 3 rounds x 5 placement points = 15
        R"({"suite":"match","scoreAfter":[[3,2,1,0],[4,5,3,2],[5,8,6,2]],"scores":[5,8,6,2]})",
        // the same rounds, but the awards carry p0 back to the top: no comeback
        R"({"suite":"match","scoreAfter":[[3,2,1,0],[4,5,3,2],[5,8,6,2]],"scores":[10,8,6,2]})", "not json",
        ""};
    const BalanceMetrics m = ComputeMetrics(lines, t);
    REQUIRE(m.trials == 8);
    REQUIRE(m.skipped == 1);
    REQUIRE(m.floorFinishRate.value == 0.25);
    REQUIRE(m.floorFinishRate.samples == 4);
    REQUIRE(m.playableWild.value == 0.5);
    REQUIRE(m.playableSensible.value == 1.0);
    REQUIRE(m.skillGap.value == 0.5);
    REQUIRE(m.skillGap.samples == 2);
    REQUIRE(m.stuckMedian.value == Catch::Approx(0.25));
    REQUIRE(m.breaksPerMinute.value == Catch::Approx(3.0));
    const ContestBalance& bridge = m.contests[static_cast<u32>(ContestType::Bridge)];
    REQUIRE(bridge.topArchetype == "a");
    REQUIRE(bridge.topArchetypeShare.value == 1.0);
    REQUIRE(bridge.viableArchetypes.value == 1.0);
    REQUIRE(bridge.partEntropy.value ==
            Catch::Approx(std::log(2.0) / std::log(static_cast<f64>(PART_TYPE_COUNT))));
    // Only a won; b, c and d never did. core-only is a baseline and is left out.
    REQUIRE(m.rotation.value == Catch::Approx(1.0 / 4.0));
    REQUIRE(m.neverTop3 == std::vector<std::string>{"b", "c", "d"});
    REQUIRE(m.comebackRate.value == 0.5);
    REQUIRE(m.comebackRate.samples == 2);
    REQUIRE(m.scoreSpread.value == Catch::Approx(6.0 / 15.0));
    REQUIRE(m.contests[static_cast<u32>(ContestType::Ring)].topArchetypeShare.samples == 0);
}

TEST_CASE("balance: empty runs report no data", "[game][sim]") {
    const BalanceMetrics m = ComputeMetrics({}, CreateDefaultTuning());
    BalanceTargets targets;
    std::string error;
    std::ifstream in(NUTS_BOLTS_TEST_ASSET_DIR "/balance_targets.json");
    std::stringstream text;
    text << in.rdbuf();
    REQUIRE(ParseBalanceTargets(text.str(), targets, error));
    REQUIRE(targets.size() == 13);
    REQUIRE(CheckTarget(m.floorFinishRate, targets, "floorFinishRate") == TargetStatus::NoData);
    REQUIRE(CheckTarget(Metric{0.65, 10}, targets, "floorFinishRate") == TargetStatus::InRange);
    REQUIRE(CheckTarget(Metric{0.5, 10}, targets, "floorFinishRate") == TargetStatus::OutOfRange);
    REQUIRE(CheckTarget(Metric{2.0, 10}, targets, "breaksPerMinute") == TargetStatus::InRange);
    REQUIRE(CheckTarget(Metric{3.5, 10}, targets, "breaksPerMinute") == TargetStatus::OutOfRange);
    const std::string report = RenderReport(m, targets, "test");
    REQUIRE(report.find("無資料") != std::string::npos);
    REQUIRE(report.find("nan") == std::string::npos);
    REQUIRE_FALSE(ParseBalanceTargets(R"({"x":{"min":"low"}})", targets, error));
    REQUIRE(error.find("x.min") != std::string::npos);
}

TEST_CASE("balance: lines split by mutator, matches stay out of the split", "[game][sim]") {
    const std::vector<std::string> lines{
        R"({"suite":"floor","event":"bridge","mutator":"wind","seconds":30,"seats":[{"finished":false}]})",
        R"({"suite":"floor","event":"bridge","mutator":"none","seconds":30,"seats":[{"finished":true}]})",
        R"({"suite":"floor","event":"bridge","seconds":30,"seats":[{"finished":true}]})", // older runs: none
        R"({"suite":"match","scoreAfter":[[3,2,1,0]],"scores":[3,2,1,0]})", "not json"};
    const auto none = FilterLinesByMutator(lines, Mutator::None);
    const auto wind = FilterLinesByMutator(lines, Mutator::Wind);
    REQUIRE(none.size() == 2);
    REQUIRE(wind.size() == 1);
    REQUIRE(ComputeMetrics(wind, CreateDefaultTuning()).floorFinishRate.value == 0.0);
    REQUIRE(ComputeMetrics(none, CreateDefaultTuning()).floorFinishRate.value == 1.0);
    REQUIRE(FilterLinesByMutator(lines, Mutator::Ice).empty());
}

TEST_CASE("balance: strict runs fail on gated metrics out of range only", "[game][sim]") {
    BalanceTargets targets;
    std::string error;
    REQUIRE(ParseBalanceTargets(
        R"({"floorFinishRate":{"min":0.6},"skillGap":{"min":0.6,"max":0.8,"gate":false},"viableArchetypes":{"min":3}})",
        targets, error));
    REQUIRE(targets.at("floorFinishRate").isGated);
    REQUIRE_FALSE(targets.at("skillGap").isGated);
    REQUIRE_FALSE(ParseBalanceTargets(R"({"x":{"min":1,"gate":"no"}})", targets, error));
    REQUIRE(error.find("x.gate") != std::string::npos);
    REQUIRE(ParseBalanceTargets(
        R"({"floorFinishRate":{"min":0.6},"skillGap":{"min":0.6,"max":0.8,"gate":false},"viableArchetypes":{"min":3}})",
        targets, error));

    BalanceMetrics m;
    m.floorFinishRate = {0.9, 10};
    m.skillGap = {0.95, 10}; // out of range, but not gated
    m.contests[static_cast<u32>(ContestType::Bridge)].viableArchetypes = {2.0, 40};
    m.contests[static_cast<u32>(ContestType::Ring)].viableArchetypes = {4.0, 40};
    REQUIRE(ListGatedFailures(m, targets) == std::vector<std::string>{"bridge.viableArchetypes"});
    m.floorFinishRate = {0.4, 10};
    REQUIRE(ListGatedFailures(m, targets) ==
            std::vector<std::string>{"floorFinishRate", "bridge.viableArchetypes"});
}
