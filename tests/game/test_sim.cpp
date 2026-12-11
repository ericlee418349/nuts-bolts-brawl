#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <fstream>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "core/rng.hpp"
#include "parts/part_catalog.hpp"
#include "replay/input_log.hpp"
#include "sim/archetypes.hpp"
#include "sim/random_blueprint.hpp"
#include "sim/trial.hpp"

using namespace prosthetic;
using namespace prosthetic::game;

namespace {

std::string readAsset(const char* name) {
    std::ifstream in(std::string(PROSTHETIC_TEST_ASSET_DIR "/") + name);
    std::stringstream text;
    text << in.rdbuf();
    return text.str();
}

bool hasLocomotion(const Blueprint& bp) {
    for (u32 i = 0; i < bp.count; ++i) {
        const PartNode& n = bp.nodes[i];
        if ((n.type == PartType::Wheel || n.type == PartType::Arm) && hasBinding(n)) {
            return true;
        }
    }
    return false;
}

} // namespace

TEST_CASE("archetypes: the built-in library matches assets/archetypes.json", "[game][sim]") {
    std::vector<Archetype> fromFile;
    std::string error;
    REQUIRE(parseArchetypes(readAsset(kArchetypesFile), fromFile, error));
    const std::vector<Archetype> builtin = builtinArchetypes();
    REQUIRE(fromFile.size() == builtin.size());
    for (std::size_t i = 0; i < builtin.size(); ++i) {
        INFO(builtin[i].name);
        REQUIRE(fromFile[i].name == builtin[i].name);
        REQUIRE(fromFile[i].kind == builtin[i].kind);
        REQUIRE(std::memcmp(&fromFile[i].blueprint, &builtin[i].blueprint, sizeof(Blueprint)) == 0);
    }
}

TEST_CASE("archetypes: ten legal rigs within budget, every style and both baselines", "[game][sim]") {
    const Tuning t = defaultTuning();
    const std::vector<Archetype> all = builtinArchetypes();
    REQUIRE(all.size() == 10);
    std::set<std::string> kinds;
    for (const Archetype& a : all) {
        INFO(a.name);
        REQUIRE(validate(a.blueprint, kMaxParts));
        REQUIRE(totalCost(a.blueprint, t) <= t.budget.initial);
        kinds.insert(a.kind);
    }
    REQUIRE(kinds.size() == 9); // eight styles and "baseline"
    REQUIRE(all[8].name == "core-only");
    REQUIRE(all[8].blueprint.count == 0);
    for (u32 i = 0; i < all[9].blueprint.count; ++i) {
        const PartNode& n = all[9].blueprint.nodes[i];
        REQUIRE(n.bind[1] == 0);
        REQUIRE(n.bind[2] == 0);
        REQUIRE(n.bind[3] == 0);
    }
}

TEST_CASE("archetypes: broken files name the rig and the part", "[game][sim]") {
    std::vector<Archetype> out;
    std::string error;
    REQUIRE_FALSE(parseArchetypes(
        R"({"archetypes":[{"name":"x","parts":[{"type":"wheeel","parent":-1,"socket":5}]}]})", out, error));
    REQUIRE(error.find("x part 0") != std::string::npos);
    REQUIRE_FALSE(parseArchetypes(
        R"({"archetypes":[{"name":"y","parts":[{"type":"arm","parent":-1,"socket":1},{"type":"arm","parent":3,"socket":0}]}]})",
        out, error));
    REQUIRE(error.find("y part 1") != std::string::npos);
    REQUIRE_FALSE(parseArchetypes(
        R"({"archetypes":[{"name":"z","parts":[{"type":"arm","parent":-1,"socket":1},{"type":"wheel","parent":-1,"socket":1}]}]})",
        out, error));
    REQUIRE(error.find("taken") != std::string::npos);
    REQUIRE_FALSE(parseArchetypes(
        R"({"archetypes":[{"name":"w","parts":[{"type":"arm","parent":-1,"socket":1,"bind":[2,0,0,0]}]}]})",
        out, error));
    REQUIRE_FALSE(parseArchetypes("[1,2]", out, error));
    REQUIRE_FALSE(parseArchetypes("not json", out, error));
    REQUIRE(out.empty());
}

TEST_CASE("random blueprints: always legal and within budget", "[game][sim]") {
    const Tuning t = defaultTuning();
    for (const BlueprintStyle style : {BlueprintStyle::Wild, BlueprintStyle::Sensible}) {
        u32 nonEmpty = 0;
        for (u64 seed = 1; seed <= 2000; ++seed) {
            Pcg32 rng(seed, 3);
            const Blueprint bp = randomBlueprint(rng, style, t);
            INFO("seed " << seed);
            REQUIRE(validate(bp, kMaxParts));
            REQUIRE(totalCost(bp, t) <= t.budget.initial + 1e-4f);
            nonEmpty += bp.count > 0 ? 1u : 0u;
        }
        REQUIRE(nonEmpty > 1500);
    }
}

TEST_CASE("random blueprints: sensible ones can move and use their keys", "[game][sim]") {
    const Tuning t = defaultTuning();
    for (u64 seed = 1; seed <= 500; ++seed) {
        Pcg32 rng(seed, 3);
        const Blueprint bp = randomBlueprint(rng, BlueprintStyle::Sensible, t);
        INFO("seed " << seed);
        REQUIRE(hasLocomotion(bp));
        for (u32 i = 0; i < bp.count; ++i) {
            if (isActuated(bp.nodes[i].type)) {
                REQUIRE(hasBinding(bp.nodes[i]));
            }
        }
        for (u32 k = 0; k < kActionButtonCount; ++k) {
            u32 n = 0;
            for (u32 i = 0; i < bp.count; ++i) {
                n += bp.nodes[i].bind[k] != 0 ? 1u : 0u;
            }
            REQUIRE(n <= 3);
        }
    }
}

TEST_CASE("random blueprints: no budget, no parts", "[game][sim]") {
    Tuning t = defaultTuning();
    t.budget.initial = 0.5f;
    Pcg32 rng(9, 3);
    REQUIRE(randomBlueprint(rng, BlueprintStyle::Wild, t).count == 0);
    REQUIRE(randomBlueprint(rng, BlueprintStyle::Sensible, t).count == 0);
}

TEST_CASE("random blueprints: the same seed gives the same design", "[game][sim]") {
    const Tuning t = defaultTuning();
    Pcg32 a(42, 3);
    Pcg32 b(42, 3);
    const Blueprint x = randomBlueprint(a, BlueprintStyle::Wild, t);
    const Blueprint y = randomBlueprint(b, BlueprintStyle::Wild, t);
    REQUIRE(std::memcmp(&x, &y, sizeof(Blueprint)) == 0);
}

namespace {

TrialSpec archetypeTrial(EventId event, u64 seed, f32 seconds) {
    const std::vector<Archetype> lib = builtinArchetypes();
    TrialSpec spec;
    spec.event = event;
    spec.seed = seed;
    spec.seconds = seconds;
    for (u32 p = 0; p < kMaxContestants; ++p) {
        const u32 id = (p * 3 + static_cast<u32>(seed)) % static_cast<u32>(lib.size());
        spec.designs[p] = lib[id].blueprint;
        spec.designIds[p] = static_cast<i16>(id);
        spec.bots[p] = BotKind::Utility;
    }
    return spec;
}

} // namespace

TEST_CASE("trials: the same spec gives the same result", "[game][sim]") {
    const Tuning t = defaultTuning();
    for (const EventId event : {EventId::Bridge, EventId::Ring, EventId::Heist}) {
        const TrialSpec spec = archetypeTrial(event, 3, 12.0f);
        const TrialResult a = runTrial(t, spec);
        const TrialResult b = runTrial(t, spec);
        INFO(kEventKeys[static_cast<u32>(event)]);
        REQUIRE(a.ticks == b.ticks);
        REQUIRE(a.hash == b.hash);
        REQUIRE(a.ticks <= static_cast<u64>(12.0f * t.physics.tickHz));
        std::set<u8> places;
        for (u32 p = 0; p < kMaxContestants; ++p) {
            places.insert(a.seats[p].place);
            REQUIRE(a.seats[p].stuckFraction >= 0.0f);
            REQUIRE(a.seats[p].stuckFraction <= 1.0f);
        }
        REQUIRE(places == std::set<u8>{1, 2, 3, 4});
    }
}

TEST_CASE("trials: core-only rigs and random designs run to the limit", "[game][sim]") {
    const Tuning t = defaultTuning();
    TrialSpec spec;
    spec.suite = TrialSuite::Random;
    spec.seconds = 10.0f;
    Pcg32 rng(5, 3);
    for (u32 p = 0; p < kMaxContestants; ++p) {
        spec.designs[p] = p == 0 ? Blueprint{} : randomBlueprint(rng, BlueprintStyle::Wild, t);
        spec.designIds[p] = p == 0 ? i16{8} : kRandomWild;
        spec.bots[p] = p % 2 == 0 ? BotKind::Utility : BotKind::Masher;
    }
    const TrialResult r = runTrial(t, spec);
    REQUIRE(r.ticks == static_cast<u64>(10.0f * t.physics.tickHz));
    const std::vector<std::string> names{"a", "b", "c", "d", "e", "f", "g", "h", "core-only"};
    const std::string line = trialJson(spec, r, names);
    REQUIRE(line.find("\"suite\":\"random\"") != std::string::npos);
    REQUIRE(line.find("\"design\":\"core-only\"") != std::string::npos);
    REQUIRE(line.find("\"design\":\"random-wild\"") != std::string::npos);
    REQUIRE(line.find('\n') == std::string::npos);
}

TEST_CASE("trials: a recorded trial verifies as a replay", "[game][sim]") {
    const Tuning t = defaultTuning();
    const TrialSpec spec = archetypeTrial(EventId::Bridge, 4, 8.0f);
    InputLog log;
    const TrialResult r = runTrial(t, spec, &log);
    REQUIRE(log.truncated == 0);
    const ReplayCheck check = verifyInputLog(log);
    REQUIRE(check.firstMismatch == kNoMismatch);
    REQUIRE(check.finalHash == r.hash);
}
