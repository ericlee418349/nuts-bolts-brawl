#include <catch2/catch_test_macros.hpp>

#include <cctype>
#include <string>

#include "batch/random_blueprint.hpp"
#include "bench/bench.hpp"
#include "blueprint/archetypes.hpp"
#include "blueprint/blueprint_code.hpp"
#include "core/rng.hpp"
#include "parts/part_catalog.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

namespace {

bool isSameDesign(const Blueprint& a, const Blueprint& b) {
    if (a.count != b.count) {
        return false;
    }
    for (u32 i = 0; i < a.count; ++i) {
        const PartNode& x = a.nodes[i];
        const PartNode& y = b.nodes[i];
        if (x.type != y.type || x.parent != y.parent || x.socket != y.socket || x.bind != y.bind) {
            return false;
        }
    }
    return true;
}

u32 getMaxParts() {
    return static_cast<u32>(createDefaultTuning().maxParts);
}

} // namespace

TEST_CASE("blueprint codes: every built-in design survives a round trip", "[blueprint][code]") {
    for (const Archetype& a : createBuiltinArchetypes()) {
        const std::string code = encodeBlueprint(a.blueprint);
        INFO(a.name << " " << code);
        CHECK(code.rfind("NB-", 0) == 0);
        CHECK(code.size() < 60); // short enough to read out or type
        const DecodedBlueprint back = decodeBlueprint(code, getMaxParts());
        REQUIRE(back.error == CodeError::None);
        CHECK(isSameDesign(back.design, a.blueprint));
    }
}

// Bindings the bench can make: none on parts without a drive, reversed only on polar ones.
static bool isBenchMakeable(const Blueprint& bp) {
    for (u32 i = 0; i < bp.count; ++i) {
        const PartGeometry& g = getPartGeometry(bp.nodes[i].type);
        for (const i8 b : bp.nodes[i].bind) {
            if ((b != 0 && g.drive == DriveType::None) || (b < 0 && !g.isPolar)) {
                return false;
            }
        }
    }
    return true;
}

TEST_CASE("blueprint codes: random designs survive a round trip", "[blueprint][code]") {
    const Tuning t = createDefaultTuning();
    Pcg32 rng(7, 11);
    u32 refused = 0;
    for (int i = 0; i < 500; ++i) {
        const Blueprint bp =
            createRandomBlueprint(rng, i % 2 == 0 ? BlueprintStyle::Wild : BlueprintStyle::Sensible, t);
        const DecodedBlueprint back = decodeBlueprint(encodeBlueprint(bp), getMaxParts());
        if (!isBenchMakeable(bp)) {
            // The simulator's wild designs bind keys the bench never offers: no player could have
            // copied such a code, so it is refused rather than built.
            CHECK(back.error == CodeError::BadDesign);
            ++refused;
            continue;
        }
        REQUIRE(back.error == CodeError::None);
        CHECK(isSameDesign(back.design, bp));
    }
    CHECK(refused < 250); // every sensible design goes through
}

TEST_CASE("blueprint codes: pasting forgives case, spaces, look-alikes and a missing prefix",
          "[blueprint][code]") {
    const Blueprint bp = createBuiltinArchetypes().front().blueprint;
    std::string code = encodeBlueprint(bp);
    std::string sloppy;
    for (const char c : code.substr(3)) {
        sloppy.push_back(c == '-' ? ' '
                                  : (c == '0' ? 'o' : (c == '1' ? 'l' : static_cast<char>(std::tolower(c)))));
    }
    const DecodedBlueprint back = decodeBlueprint("  " + sloppy + "\n", getMaxParts());
    REQUIRE(back.error == CodeError::None);
    CHECK(isSameDesign(back.design, bp));
}

TEST_CASE("blueprint codes: a lowercase prefix or the old PO- prefix still decodes", "[blueprint][code]") {
    const Blueprint bp = createBuiltinArchetypes().front().blueprint;
    const std::string body = encodeBlueprint(bp).substr(3);
    for (const std::string prefix : {"nb-", "PO-", "po "}) {
        INFO(prefix);
        const DecodedBlueprint back = decodeBlueprint(prefix + body, getMaxParts());
        REQUIRE(back.error == CodeError::None);
        CHECK(isSameDesign(back.design, bp));
    }
}

TEST_CASE("blueprint codes: a mistyped, cut or foreign code is refused", "[blueprint][code]") {
    const u32 limit = getMaxParts();
    CHECK(decodeBlueprint("", limit).error == CodeError::Empty);
    CHECK(decodeBlueprint("hello world!", limit).error == CodeError::BadCharacter);
    for (const Archetype& a : createBuiltinArchetypes()) {
        const std::string code = encodeBlueprint(a.blueprint);
        // Every single-character change is caught (the checksum covers each bit).
        for (std::size_t i = 3; i < code.size(); ++i) {
            if (code[i] == '-') {
                continue;
            }
            std::string typo = code;
            typo[i] = code[i] == 'Z' ? 'Y' : 'Z';
            const DecodedBlueprint d = decodeBlueprint(typo, limit);
            INFO(a.name << " " << typo);
            CHECK(d.error != CodeError::None);
            CHECK(d.design.count == 0);
        }
        CHECK(decodeBlueprint(code.substr(0, code.size() - 4), limit).error != CodeError::None);
        CHECK(decodeBlueprint(code + "7", limit).error != CodeError::None);
    }
}

TEST_CASE("blueprint codes: a design over the part limit is refused", "[blueprint][code]") {
    Blueprint bp;
    for (u32 i = 0; i < 8; ++i) {
        REQUIRE(addPart(bp, kCoreParent, i, PartType::Paddle) == EditResult::Ok);
    }
    const std::string code = encodeBlueprint(bp);
    CHECK(decodeBlueprint(code, 8).error == CodeError::None);
    CHECK(decodeBlueprint(code, 7).error == CodeError::BadDesign);
}

TEST_CASE("blueprint codes: picked-up flags are dropped", "[blueprint][code]") {
    Blueprint bp = createBuiltinArchetypes().front().blueprint;
    markPartsFree(bp);
    const DecodedBlueprint back = decodeBlueprint(encodeBlueprint(bp), getMaxParts());
    REQUIRE(back.error == CodeError::None);
    for (u32 i = 0; i < back.design.count; ++i) {
        CHECK(back.design.nodes[i].flags == 0);
    }
}

TEST_CASE("bench: a loaded code replaces the design only within budget", "[game][bench][code]") {
    const Tuning t = createDefaultTuning();
    BenchPlayer bp{};
    bp.budget = t.budget.initial;
    bp.preview = PartType::Wheel;
    const Blueprint design = createBuiltinArchetypes().front().blueprint;
    REQUIRE(computeTotalCost(design, t) <= bp.budget);

    BenchCommand load{BenchCommandType::Load};
    load.design = design;
    applyBenchCommand(bp, load, t);
    CHECK(bp.message == BenchMessage::Loaded);
    CHECK(isSameDesign(bp.design, design));
    CHECK(bp.needsRebuild == 1);

    BenchPlayer poor{};
    poor.budget = 0.5f;
    applyBenchCommand(poor, load, t);
    CHECK(poor.message == BenchMessage::OverBudget);
    CHECK(poor.design.count == 0);

    applyBenchCommand(poor, BenchCommand{BenchCommandType::Note, static_cast<u8>(BenchMessage::Copied)}, t);
    CHECK(poor.message == BenchMessage::Copied);
}
