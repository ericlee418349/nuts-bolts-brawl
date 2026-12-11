#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>

#include "asset/asset_systems.hpp"
#include "theme.hpp"

using prosthetic::Color;
using prosthetic::f32;
using prosthetic::game::parseTheme;
using prosthetic::game::Theme;

TEST_CASE("parseTheme overrides only the listed fields", "[game][asset]") {
    Theme t;
    std::string error;
    REQUIRE(parseTheme(R"({"players": ["#000000"], "cursor": "#ffffff"})", t, error));
    REQUIRE(t.players[0].r == 0.0f);
    REQUIRE(t.players[1].b == Theme{}.players[1].b); // untouched
    REQUIRE(t.cursor.g == 1.0f);
}

TEST_CASE("parseTheme puts a field taken out of the file back to its default", "[game][asset]") {
    Theme t;
    std::string error;
    REQUIRE(parseTheme(R"({"cursor": "#000000"})", t, error));
    REQUIRE(t.cursor.g == 0.0f);
    REQUIRE(parseTheme("{}", t, error));
    REQUIRE(t.cursor.g == Theme{}.cursor.g);
}

TEST_CASE("parseTheme rejects bad values and leaves the theme unchanged", "[game][asset]") {
    Theme t;
    std::string error;
    REQUIRE_FALSE(parseTheme(R"({"terrain": "grey"})", t, error));
    REQUIRE(error == "terrain must be a colour like \"#ff8c42\"");
    REQUIRE_FALSE(parseTheme(R"({"players": ["#000000", 3]})", t, error));
    REQUIRE(error == "players[1] must be a colour like \"#ff8c42\"");
    REQUIRE(t.players[0].r == Theme{}.players[0].r);
}

TEST_CASE("the shipped theme.json matches the built-in defaults", "[game][asset]") {
    std::string text;
    std::string error;
    REQUIRE(prosthetic::asset::readTextFile(std::filesystem::path(PROSTHETIC_TEST_ASSET_DIR) / "theme.json",
                                            text, error));
    Theme fromFile;
    REQUIRE(parseTheme(text, fromFile, error));
    const Theme defaults;
    auto near = [](f32 a, f32 b) { return std::fabs(a - b) < 1.0f / 255.0f; };
    const std::array<Color Theme::*, 18> colors{
        &Theme::background, &Theme::backgroundDot, &Theme::terrain,  &Theme::terrainDark, &Theme::hazard,
        &Theme::debris,     &Theme::text,          &Theme::textSoft, &Theme::cursor,      &Theme::paper,
        &Theme::paperLine,  &Theme::tape,          &Theme::sticky,   &Theme::mat,         &Theme::matLine,
        &Theme::shadow,     &Theme::button,        &Theme::outline};
    for (const auto member : colors) {
        REQUIRE(near((fromFile.*member).r, (defaults.*member).r));
        REQUIRE(near((fromFile.*member).g, (defaults.*member).g));
        REQUIRE(near((fromFile.*member).b, (defaults.*member).b));
    }
    for (std::size_t i = 0; i < defaults.players.size(); ++i) {
        REQUIRE(near(fromFile.players[i].r, defaults.players[i].r));
        REQUIRE(near(fromFile.players[i].g, defaults.players[i].g));
    }
}
