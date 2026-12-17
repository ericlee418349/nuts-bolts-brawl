#include <catch2/catch_test_macros.hpp>

#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

#include "parts/part_catalog.hpp"
#include "tuning/tuning.hpp"

using namespace nuts_bolts;
using namespace nuts_bolts::game;

TEST_CASE("assets/tuning.json matches the compiled-in defaults", "[tuning]") {
    std::ifstream in(NUTS_BOLTS_TEST_ASSET_DIR "/tuning.json");
    REQUIRE(in.good());
    std::stringstream text;
    text << in.rdbuf();
    const nlohmann::json json = nlohmann::json::parse(text.str());
    Tuning fromFile;
    std::string error;
    REQUIRE(parseTuning(json, fromFile, error));
    CHECK(describeChanges(fromFile, createDefaultTuning()).empty());
    CHECK(hashTuning(fromFile) == hashTuning(createDefaultTuning()));
}

TEST_CASE("every tuning value in the file is a known field", "[tuning]") {
    // A key in the file that no field reads would be a value someone edits to no effect.
    std::ifstream in(NUTS_BOLTS_TEST_ASSET_DIR "/tuning.json");
    const nlohmann::json json = nlohmann::json::parse(in);
    Tuning t = createDefaultTuning();
    u32 fields = 0;
    visitTuning(t, [&](const char*, f32&) { ++fields; });
    u32 leaves = 0;
    auto count = [&](auto& self, const nlohmann::json& node) -> void {
        if (node.is_number()) {
            ++leaves;
            return;
        }
        for (const auto& child : node) {
            self(self, child);
        }
    };
    count(count, json);
    u32 partFields = 0;
    PartStats& first = t.parts[0];
    visitTuning(t, [&](const char*, f32& f) {
        const auto* p = reinterpret_cast<const unsigned char*>(&f);
        const auto* base = reinterpret_cast<const unsigned char*>(&first);
        partFields += p >= base && p < base + sizeof(PartStats) ? 1u : 0u;
    });
    u32 partFieldsUnused = 0;
    for (u32 i = 0; i < kPartTypeCount; ++i) {
        partFieldsUnused += partFields - static_cast<u32>(json["parts"][kPartKeys[i]].size());
    }
    CHECK(leaves + partFieldsUnused == fields);
}

TEST_CASE("applyOverrides changes named values and rejects typos", "[tuning]") {
    Tuning t = createDefaultTuning();
    std::string error;
    REQUIRE(applyOverrides("core.maxMoveSpeed=8, parts.wheel.speed = 20,placementPoints.0=7", t, error));
    CHECK(t.core.maxMoveSpeed == 8.0f);
    CHECK(getPartStats(t, PartType::Wheel).speed == 20.0f);
    CHECK(t.placementPoints[0] == 7.0f);
    CHECK(describeChanges(t, createDefaultTuning()) ==
          "core.maxMoveSpeed=8,placementPoints.0=7,parts.wheel.speed=20");

    const Tuning before = t;
    CHECK_FALSE(applyOverrides("core.maxMoveSped=8", t, error));
    CHECK(error == "no tuning value named core.maxMoveSped");
    CHECK_FALSE(applyOverrides("core.radius=abc", t, error));
    CHECK(hashTuning(t) == hashTuning(before));
}

TEST_CASE("a wrongly typed field is reported with its path", "[tuning]") {
    Tuning t = createDefaultTuning();
    std::string error;
    CHECK_FALSE(parseTuning(nlohmann::json::parse(R"({"core":{"radius":"big"}})"), t, error));
    CHECK(error == "core.radius must be a number");
    CHECK(t.core.radius == createDefaultTuning().core.radius);
}

TEST_CASE("an unknown key in a tuning file is an error, not a silent no-op", "[tuning]") {
    Tuning t = createDefaultTuning();
    std::string error;
    CHECK_FALSE(parseTuning(nlohmann::json::parse(R"({"core":{"raduis":0.6}})"), t, error));
    CHECK(error == "unknown tuning value core.raduis");
    CHECK_FALSE(parseTuning(nlohmann::json::parse(R"({"placementPoints":[3,2,1,0,9]})"), t, error));
    CHECK(error == "unknown tuning value placementPoints.4");
    CHECK(hashTuning(t) == hashTuning(createDefaultTuning()));
}

TEST_CASE("tuning values out of range are refused wherever they come from", "[tuning]") {
    Tuning t = createDefaultTuning();
    std::string error;
    REQUIRE(validateTuning(t, error));
    CHECK_FALSE(parseTuning(nlohmann::json::parse(R"({"physics":{"tickHz":0}})"), t, error));
    CHECK(error.rfind("physics.tickHz must be within", 0) == 0);
    CHECK_FALSE(parseTuning(nlohmann::json::parse(R"({"gravity":1e300})"), t, error));
    CHECK(error == "gravity must be a finite number");
    CHECK_FALSE(applyOverrides("physics.subSteps=0", t, error));
    CHECK_FALSE(applyOverrides("replay.bufferSeconds=-1", t, error));
    CHECK_FALSE(applyOverrides("placementPoints.0=-3", t, error));
    CHECK(hashTuning(t) == hashTuning(createDefaultTuning()));
}

TEST_CASE("part geometry matches the prototype", "[parts]") {
    CHECK(getPartGeometry(PartType::Arm).socketCount == 1);
    CHECK(getPartGeometry(PartType::Wheel).socketCount == 0);
    CHECK(getPartGeometry(PartType::Anchor).socketCount == 3);
    CHECK(getPartGeometry(PartType::Claw).shapeCount == 3);
    CHECK(getPartGeometry(PartType::Thruster).drive == DriveType::Thrust);
    CHECK_FALSE(isActuated(PartType::Anchor));
    const Socket top = getCoreSocket(0.5f, 2);
    CHECK(top.position.y > 0.49f);
}
