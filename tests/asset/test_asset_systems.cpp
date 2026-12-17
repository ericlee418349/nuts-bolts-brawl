#include <catch2/catch_test_macros.hpp>

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "asset/asset_components.hpp"
#include "asset/asset_systems.hpp"
#include "asset/json_fields.hpp"
#include "ecs/scheduler.hpp"
#include "ecs/world.hpp"

using nuts_bolts::Color;
using nuts_bolts::f32;
using nuts_bolts::ecs::Entity;
using nuts_bolts::ecs::Scheduler;
using nuts_bolts::ecs::TickContext;
using nuts_bolts::ecs::World;
using namespace nuts_bolts::asset;
namespace fs = std::filesystem;

namespace {

// A tiny typed asset: one number read from {"value": n}.
struct NumberAsset {
    f32 value = -1.0f;
};

bool ParseNumberAsset(const std::string& text, NumberAsset& out, std::string& error) {
    nlohmann::json root;
    if (!ParseObject(text, root, error)) {
        return false;
    }
    return ReadNumber(root, "value", out.value, error);
}

void ParseNumberSystem(World& w, const TickContext&) {
    ParseChangedAssets<NumberAsset>(w, &ParseNumberAsset);
}

// A scratch directory removed when the test ends.
struct TempDir {
    fs::path path;
    TempDir() {
        path = fs::temp_directory_path() /
               ("nuts_bolts_asset_test_" +
                std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
        fs::create_directories(path);
    }
    ~TempDir() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
    TempDir(const TempDir&) = delete;
    TempDir& operator=(const TempDir&) = delete;
};

void WriteFile(const fs::path& p, const std::string& text) {
    std::ofstream(p, std::ios::binary) << text;
}

// Moves the write time forward so the next poll sees a change even on coarse file systems.
void SetLaterWriteTime(const fs::path& p, int seconds) {
    fs::last_write_time(p, fs::last_write_time(p) + std::chrono::seconds(seconds));
}

// An asset World that polls every frame.
struct AssetFixture {
    World w;
    Scheduler s;
    nuts_bolts::u64 frame = 0;

    AssetFixture() {
        RegisterAssetComponents(w);
        w.RegisterComponent<NumberAsset>("NumberAsset");
        SpawnAssetWatch(w, 1);
        s.Add(AssetPhase::Watch, "poll", &PollAssetFilesSystem);
        s.Add(AssetPhase::Parse, "parse", &ParseNumberSystem);
    }
    void Tick() { s.Tick(w, TickContext{frame++, 0.0f, {}}); }
};

} // namespace

TEST_CASE("an asset file is read and parsed on the first tick", "[asset]") {
    TempDir dir;
    WriteFile(dir.path / "n.json", R"({"value": 3})");
    AssetFixture f;
    const Entity e = SpawnAsset<NumberAsset>(f.w, dir.path / "n.json");
    f.Tick();
    REQUIRE(f.w.Get<NumberAsset>(e)->value == 3.0f);
    REQUIRE(f.w.Get<AssetText>(e)->version == 1);
    REQUIRE(f.w.Get<AssetParsed>(e)->version == 1);
    REQUIRE_FALSE(f.w.Has<AssetError>(e));
}

TEST_CASE("an edited asset file reloads; an unchanged one is not read again", "[asset]") {
    TempDir dir;
    const fs::path p = dir.path / "n.json";
    WriteFile(p, R"({"value": 1})");
    AssetFixture f;
    const Entity e = SpawnAsset<NumberAsset>(f.w, p);
    f.Tick();
    f.Tick();
    REQUIRE(f.w.Get<AssetText>(e)->version == 1);

    WriteFile(p, R"({"value": 2})");
    SetLaterWriteTime(p, 5);
    f.Tick();
    REQUIRE(f.w.Get<NumberAsset>(e)->value == 2.0f);
    REQUIRE(f.w.Get<AssetText>(e)->version == 2);
}

TEST_CASE("a broken edit keeps the last good value and reports an error until fixed", "[asset]") {
    TempDir dir;
    const fs::path p = dir.path / "n.json";
    WriteFile(p, R"({"value": 1})");
    AssetFixture f;
    const Entity e = SpawnAsset<NumberAsset>(f.w, p);
    f.Tick();

    WriteFile(p, R"({"value": "oops"})");
    SetLaterWriteTime(p, 5);
    f.Tick();
    REQUIRE(f.w.Get<NumberAsset>(e)->value == 1.0f);
    REQUIRE(f.w.Has<AssetError>(e));
    REQUIRE(f.w.Get<AssetError>(e)->message == "value must be a number");

    WriteFile(p, R"({"value": 4})");
    SetLaterWriteTime(p, 10);
    f.Tick();
    REQUIRE(f.w.Get<NumberAsset>(e)->value == 4.0f);
    REQUIRE_FALSE(f.w.Has<AssetError>(e));
}

TEST_CASE("a missing asset file keeps the defaults", "[asset]") {
    TempDir dir;
    AssetFixture f;
    const Entity e = SpawnAsset<NumberAsset>(f.w, dir.path / "absent.json", NumberAsset{7.0f});
    f.Tick();
    f.Tick();
    REQUIRE(f.w.Get<NumberAsset>(e)->value == 7.0f);
    REQUIRE(f.w.Get<AssetText>(e)->version == 0);
    REQUIRE_FALSE(f.w.Get<AssetFile>(e)->isFound);
}

TEST_CASE("files are only polled every framesBetweenPolls frames", "[asset]") {
    TempDir dir;
    const fs::path p = dir.path / "n.json";
    WriteFile(p, R"({"value": 1})");
    World w;
    Scheduler s;
    RegisterAssetComponents(w);
    w.RegisterComponent<NumberAsset>("NumberAsset");
    SpawnAssetWatch(w, 3);
    s.Add(AssetPhase::Watch, "poll", &PollAssetFilesSystem);
    const Entity e = SpawnAsset<NumberAsset>(w, p);
    s.Tick(w, TickContext{0, 0.0f, {}}); // polls
    WriteFile(p, R"({"value": 2})");
    SetLaterWriteTime(p, 5);
    s.Tick(w, TickContext{1, 0.0f, {}});
    s.Tick(w, TickContext{2, 0.0f, {}});
    REQUIRE(w.Get<AssetText>(e)->version == 1);
    s.Tick(w, TickContext{3, 0.0f, {}}); // polls again
    REQUIRE(w.Get<AssetText>(e)->version == 2);
}

TEST_CASE("parseHexColor reads #rrggbb and #rrggbbaa only", "[asset]") {
    Color c{};
    REQUIRE(ParseHexColor("#ff0080", c));
    REQUIRE(c.r == 1.0f);
    REQUIRE(c.g == 0.0f);
    REQUIRE(c.b == 128.0f / 255.0f);
    REQUIRE(c.a == 1.0f);
    REQUIRE(ParseHexColor("#00000000", c));
    REQUIRE(c.a == 0.0f);
    REQUIRE_FALSE(ParseHexColor("ff0080", c));
    REQUIRE_FALSE(ParseHexColor("#ff008", c));
    REQUIRE_FALSE(ParseHexColor("#gg0080", c));
}

TEST_CASE("parseObject accepts comments and rejects non-objects", "[asset]") {
    nlohmann::json j;
    std::string error;
    REQUIRE(ParseObject("// note\n{\"a\": 1}", j, error));
    REQUIRE_FALSE(ParseObject("[1, 2]", j, error));
    REQUIRE(error == "the top level must be an object");
    REQUIRE_FALSE(ParseObject("{", j, error));
    REQUIRE(error == "not valid JSON");
}
