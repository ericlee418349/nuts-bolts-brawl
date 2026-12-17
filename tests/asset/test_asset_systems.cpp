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

bool parseNumberAsset(const std::string& text, NumberAsset& out, std::string& error) {
    nlohmann::json root;
    if (!parseObject(text, root, error)) {
        return false;
    }
    return readNumber(root, "value", out.value, error);
}

void parseNumberSystem(World& w, const TickContext&) {
    parseChangedAssets<NumberAsset>(w, &parseNumberAsset);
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

void writeFile(const fs::path& p, const std::string& text) {
    std::ofstream(p, std::ios::binary) << text;
}

// Moves the write time forward so the next poll sees a change even on coarse file systems.
void setLaterWriteTime(const fs::path& p, int seconds) {
    fs::last_write_time(p, fs::last_write_time(p) + std::chrono::seconds(seconds));
}

// An asset World that polls every frame.
struct AssetFixture {
    World w;
    Scheduler s;
    nuts_bolts::u64 frame = 0;

    AssetFixture() {
        registerAssetComponents(w);
        w.registerComponent<NumberAsset>("NumberAsset");
        spawnAssetWatch(w, 1);
        s.add(AssetPhase::Watch, "poll", &pollAssetFilesSystem);
        s.add(AssetPhase::Parse, "parse", &parseNumberSystem);
    }
    void tick() { s.tick(w, TickContext{frame++, 0.0f, {}}); }
};

} // namespace

TEST_CASE("an asset file is read and parsed on the first tick", "[asset]") {
    TempDir dir;
    writeFile(dir.path / "n.json", R"({"value": 3})");
    AssetFixture f;
    const Entity e = spawnAsset<NumberAsset>(f.w, dir.path / "n.json");
    f.tick();
    REQUIRE(f.w.get<NumberAsset>(e)->value == 3.0f);
    REQUIRE(f.w.get<AssetText>(e)->version == 1);
    REQUIRE(f.w.get<AssetParsed>(e)->version == 1);
    REQUIRE_FALSE(f.w.has<AssetError>(e));
}

TEST_CASE("an edited asset file reloads; an unchanged one is not read again", "[asset]") {
    TempDir dir;
    const fs::path p = dir.path / "n.json";
    writeFile(p, R"({"value": 1})");
    AssetFixture f;
    const Entity e = spawnAsset<NumberAsset>(f.w, p);
    f.tick();
    f.tick();
    REQUIRE(f.w.get<AssetText>(e)->version == 1);

    writeFile(p, R"({"value": 2})");
    setLaterWriteTime(p, 5);
    f.tick();
    REQUIRE(f.w.get<NumberAsset>(e)->value == 2.0f);
    REQUIRE(f.w.get<AssetText>(e)->version == 2);
}

TEST_CASE("a broken edit keeps the last good value and reports an error until fixed", "[asset]") {
    TempDir dir;
    const fs::path p = dir.path / "n.json";
    writeFile(p, R"({"value": 1})");
    AssetFixture f;
    const Entity e = spawnAsset<NumberAsset>(f.w, p);
    f.tick();

    writeFile(p, R"({"value": "oops"})");
    setLaterWriteTime(p, 5);
    f.tick();
    REQUIRE(f.w.get<NumberAsset>(e)->value == 1.0f);
    REQUIRE(f.w.has<AssetError>(e));
    REQUIRE(f.w.get<AssetError>(e)->message == "value must be a number");

    writeFile(p, R"({"value": 4})");
    setLaterWriteTime(p, 10);
    f.tick();
    REQUIRE(f.w.get<NumberAsset>(e)->value == 4.0f);
    REQUIRE_FALSE(f.w.has<AssetError>(e));
}

TEST_CASE("a missing asset file keeps the defaults", "[asset]") {
    TempDir dir;
    AssetFixture f;
    const Entity e = spawnAsset<NumberAsset>(f.w, dir.path / "absent.json", NumberAsset{7.0f});
    f.tick();
    f.tick();
    REQUIRE(f.w.get<NumberAsset>(e)->value == 7.0f);
    REQUIRE(f.w.get<AssetText>(e)->version == 0);
    REQUIRE_FALSE(f.w.get<AssetFile>(e)->isFound);
}

TEST_CASE("files are only polled every framesBetweenPolls frames", "[asset]") {
    TempDir dir;
    const fs::path p = dir.path / "n.json";
    writeFile(p, R"({"value": 1})");
    World w;
    Scheduler s;
    registerAssetComponents(w);
    w.registerComponent<NumberAsset>("NumberAsset");
    spawnAssetWatch(w, 3);
    s.add(AssetPhase::Watch, "poll", &pollAssetFilesSystem);
    const Entity e = spawnAsset<NumberAsset>(w, p);
    s.tick(w, TickContext{0, 0.0f, {}}); // polls
    writeFile(p, R"({"value": 2})");
    setLaterWriteTime(p, 5);
    s.tick(w, TickContext{1, 0.0f, {}});
    s.tick(w, TickContext{2, 0.0f, {}});
    REQUIRE(w.get<AssetText>(e)->version == 1);
    s.tick(w, TickContext{3, 0.0f, {}}); // polls again
    REQUIRE(w.get<AssetText>(e)->version == 2);
}

TEST_CASE("parseHexColor reads #rrggbb and #rrggbbaa only", "[asset]") {
    Color c{};
    REQUIRE(parseHexColor("#ff0080", c));
    REQUIRE(c.r == 1.0f);
    REQUIRE(c.g == 0.0f);
    REQUIRE(c.b == 128.0f / 255.0f);
    REQUIRE(c.a == 1.0f);
    REQUIRE(parseHexColor("#00000000", c));
    REQUIRE(c.a == 0.0f);
    REQUIRE_FALSE(parseHexColor("ff0080", c));
    REQUIRE_FALSE(parseHexColor("#ff008", c));
    REQUIRE_FALSE(parseHexColor("#gg0080", c));
}

TEST_CASE("parseObject accepts comments and rejects non-objects", "[asset]") {
    nlohmann::json j;
    std::string error;
    REQUIRE(parseObject("// note\n{\"a\": 1}", j, error));
    REQUIRE_FALSE(parseObject("[1, 2]", j, error));
    REQUIRE(error == "the top level must be an object");
    REQUIRE_FALSE(parseObject("{", j, error));
    REQUIRE(error == "not valid JSON");
}
