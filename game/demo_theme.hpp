#pragma once

#include <array>
#include <string>

#include "core/color.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"
#include "input/input_components.hpp"

namespace prosthetic::game {

// How the demo looks; loaded from assets/demo_theme.json. The defaults are the built-in look,
// used when the file is missing. View-only, so it hot-reloads (see asset_components.hpp).
struct DemoTheme {
    Color background{0.106f, 0.122f, 0.165f, 1.0f};
    Color arena{0.29f, 0.33f, 0.42f, 1.0f};
    Color drift{1.0f, 0.62f, 0.26f, 1.0f};
    f32 driftSize = 1.4f; // world units
    // Player colours follow the prototype: orange, blue, green, pink.
    std::array<Color, input::kMaxLocalPlayers> players{{{1.0f, 0.55f, 0.26f, 1.0f},
                                                        {0.24f, 0.72f, 1.0f, 1.0f},
                                                        {0.36f, 0.86f, 0.45f, 1.0f},
                                                        {1.0f, 0.45f, 0.75f, 1.0f}}};
    f32 playerRadius = 2.8f;     // world units
    f32 playerJumpRadius = 3.7f; // while jump is held
};

inline constexpr const char* kDemoThemeFile = "demo_theme.json";

// Applies the fields present in text on top of theme. Sizes must be positive.
bool parseDemoTheme(const std::string& text, DemoTheme& theme, std::string& error);

// AssetPhase::Parse system for DemoTheme assets.
void parseDemoThemeSystem(ecs::World& w, const ecs::TickContext& ctx);

} // namespace prosthetic::game
