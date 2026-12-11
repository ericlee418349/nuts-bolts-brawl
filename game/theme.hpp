#pragma once

#include <array>
#include <string>

#include "core/color.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"
#include "input/input_components.hpp"

namespace prosthetic::game {

// How the game looks, loaded from assets/theme.json and reloaded when the file is saved.
// Purely visual: the simulation never reads it.
struct Theme {
    Color background{0.106f, 0.122f, 0.165f, 1.0f};
    Color terrain{0.29f, 0.33f, 0.42f, 1.0f};
    Color hazard{0.85f, 0.33f, 0.31f, 1.0f};
    Color debris{0.55f, 0.57f, 0.62f, 1.0f};
    Color text{0.92f, 0.93f, 0.96f, 1.0f};
    Color cursor{1.0f, 0.84f, 0.25f, 1.0f};
    // Player colours follow the prototype: orange, blue, green, pink.
    std::array<Color, input::kMaxLocalPlayers> players{{{1.0f, 0.55f, 0.26f, 1.0f},
                                                        {0.24f, 0.72f, 1.0f, 1.0f},
                                                        {0.36f, 0.86f, 0.45f, 1.0f},
                                                        {1.0f, 0.45f, 0.75f, 1.0f}}};
};

inline constexpr const char* kThemeFile = "theme.json";

// Replaces theme with the defaults overridden by the fields present in text. On any error
// theme is left unchanged.
bool parseTheme(const std::string& text, Theme& theme, std::string& error);
// Asset World Parse phase: re-parses changed Theme files.
void parseThemeSystem(ecs::World& w, const ecs::TickContext& ctx);

} // namespace prosthetic::game
