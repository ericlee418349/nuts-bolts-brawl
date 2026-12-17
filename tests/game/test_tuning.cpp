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
    REQUIRE(ParseTuning(json, fromFile, error));
    CHECK(DescribeChanges(fromFile, CreateDefaultTuning()).empty());
    CHECK(HashTuning(fromFile) == HashTuning(CreateDefaultTuning()));
}

TEST_CASE("every tuning value in the file is a known field", "[tuning]") {
    // A key in the file that no field reads would be a value someone edits to no effect.
    std::ifstream in(NUTS_BOLTS_TEST_ASSET_DIR "/tuning.json");
    const nlohmann::json json = nlohmann::json::parse(in);
    Tuning t = CreateDefaultTuning();
    u32 fields = 0;
    VisitTuning(t, [&](const char*, f32&) { ++fields; });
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
    VisitTuning(t, [&](const char*, f32& f) {
        const auto* p = reinterpret_cast<const unsigned char*>(&f);
        const auto* base = reinterpret_cast<const unsigned char*>(&first);
        partFields += p >= base && p < base + sizeof(PartStats) ? 1u : 0u;
    });
    u32 partFieldsUnused = 0;
    for (u32 i = 0; i < PART_TYPE_COUNT; ++i) {
        partFieldsUnused += partFields - static_cast<u32>(json["parts"][PART_KEYS[i]].size());
    }
    CHECK(leaves + partFieldsUnused == fields);
}

TEST_CASE("applyOverrides changes named values and rejects typos", "[tuning]") {
    Tuning t = CreateDefaultTuning();
    std::string error;
    REQUIRE(ApplyOverrides("core.maxMoveSpeed=8, parts.wheel.speed = 20,placementPoints.0=7", t, error));
    CHECK(t.core.maxMoveSpeed == 8.0f);
    CHECK(GetPartStats(t, PartType::Wheel).speed == 20.0f);
    CHECK(t.placementPoints[0] == 7.0f);
    CHECK(DescribeChanges(t, CreateDefaultTuning()) ==
          "core.maxMoveSpeed=8,placementPoints.0=7,parts.wheel.speed=20");

    const Tuning before = t;
    CHECK_FALSE(ApplyOverrides("core.maxMoveSped=8", t, error));
    CHECK(error == "no tuning value named core.maxMoveSped");
    CHECK_FALSE(ApplyOverrides("core.radius=abc", t, error));
    CHECK(HashTuning(t) == HashTuning(before));
}

TEST_CASE("a wrongly typed field is reported with its path", "[tuning]") {
    Tuning t = CreateDefaultTuning();
    std::string error;
    CHECK_FALSE(ParseTuning(nlohmann::json::parse(R"({"core":{"radius":"big"}})"), t, error));
    CHECK(error == "core.radius must be a number");
    CHECK(t.core.radius == CreateDefaultTuning().core.radius);
}

TEST_CASE("an unknown key in a tuning file is an error, not a silent no-op", "[tuning]") {
    Tuning t = CreateDefaultTuning();
    std::string error;
    CHECK_FALSE(ParseTuning(nlohmann::json::parse(R"({"core":{"raduis":0.6}})"), t, error));
    CHECK(error == "unknown tuning value core.raduis");
    CHECK_FALSE(ParseTuning(nlohmann::json::parse(R"({"placementPoints":[3,2,1,0,9]})"), t, error));
    CHECK(error == "unknown tuning value placementPoints.4");
    CHECK(HashTuning(t) == HashTuning(CreateDefaultTuning()));
}

TEST_CASE("tuning values out of range are refused wherever they come from", "[tuning]") {
    Tuning t = CreateDefaultTuning();
    std::string error;
    REQUIRE(ValidateTuning(t, error));
    CHECK_FALSE(ParseTuning(nlohmann::json::parse(R"({"physics":{"tickHz":0}})"), t, error));
    CHECK(error.rfind("physics.tickHz must be within", 0) == 0);
    CHECK_FALSE(ParseTuning(nlohmann::json::parse(R"({"gravity":1e300})"), t, error));
    CHECK(error == "gravity must be a finite number");
    CHECK_FALSE(ApplyOverrides("physics.subSteps=0", t, error));
    CHECK_FALSE(ApplyOverrides("replay.bufferSeconds=-1", t, error));
    CHECK_FALSE(ApplyOverrides("placementPoints.0=-3", t, error));
    CHECK(HashTuning(t) == HashTuning(CreateDefaultTuning()));
}

TEST_CASE("part geometry matches the prototype", "[parts]") {
    CHECK(GetPartGeometry(PartType::Arm).socketCount == 1);
    CHECK(GetPartGeometry(PartType::Wheel).socketCount == 0);
    CHECK(GetPartGeometry(PartType::Anchor).socketCount == 3);
    CHECK(GetPartGeometry(PartType::Claw).shapeCount == 3);
    CHECK(GetPartGeometry(PartType::Thruster).drive == DriveType::Thrust);
    CHECK_FALSE(IsActuated(PartType::Anchor));
    const Socket top = GetCoreSocket(0.5f, 2);
    CHECK(top.position.y > 0.49f);
}
