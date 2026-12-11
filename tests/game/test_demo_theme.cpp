#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

#include "asset/asset_systems.hpp"
#include "demo_theme.hpp"

using prosthetic::game::DemoTheme;
using prosthetic::game::parseDemoTheme;

TEST_CASE("parseDemoTheme overrides only the listed fields", "[game][asset]") {
    DemoTheme t;
    std::string error;
    REQUIRE(parseDemoTheme(R"({"players": {"radius": 5, "colors": ["#000000"]}})", t, error));
    REQUIRE(t.playerRadius == 5.0f);
    REQUIRE(t.players[0].r == 0.0f);
    REQUIRE(t.players[1].b == DemoTheme{}.players[1].b); // untouched
    REQUIRE(t.driftSize == DemoTheme{}.driftSize);
}

TEST_CASE("parseDemoTheme rejects bad values and leaves the theme unchanged", "[game][asset]") {
    DemoTheme t;
    std::string error;
    REQUIRE_FALSE(parseDemoTheme(R"({"players": {"radius": -1}})", t, error));
    REQUIRE(error == "players.radius must be greater than 0");
    REQUIRE(t.playerRadius == DemoTheme{}.playerRadius);

    REQUIRE_FALSE(parseDemoTheme(R"({"drift": {"color": "orange"}})", t, error));
    REQUIRE(error == "drift.color must be a colour like \"#ff8c42\"");

    REQUIRE_FALSE(parseDemoTheme(
        R"({"players": {"colors": ["#000000", "#000000", "#000000", "#000000", "#000000"]}})", t, error));
}

TEST_CASE("the shipped demo_theme.json matches the built-in defaults", "[game][asset]") {
    std::string text;
    std::string error;
    REQUIRE(prosthetic::asset::readTextFile(
        std::filesystem::path(PROSTHETIC_TEST_ASSET_DIR) / "demo_theme.json", text, error));
    DemoTheme fromFile;
    REQUIRE(parseDemoTheme(text, fromFile, error));
    const DemoTheme defaults;
    auto near = [](float a, float b) { return a - b < 0.003f && b - a < 0.003f; }; // one 8-bit step
    REQUIRE(near(fromFile.background.r, defaults.background.r));
    REQUIRE(near(fromFile.arena.b, defaults.arena.b));
    for (std::size_t i = 0; i < defaults.players.size(); ++i) {
        REQUIRE(near(fromFile.players[i].r, defaults.players[i].r));
        REQUIRE(near(fromFile.players[i].g, defaults.players[i].g));
        REQUIRE(near(fromFile.players[i].b, defaults.players[i].b));
    }
    REQUIRE(fromFile.playerRadius == defaults.playerRadius);
    REQUIRE(fromFile.playerJumpRadius == defaults.playerJumpRadius);
    REQUIRE(fromFile.driftSize == defaults.driftSize);
}
