#pragma once

#include <array>
#include <string>

#include "core/color.hpp"
#include "core/types.hpp"
#include "ecs/scheduler.hpp"
#include "input/input_components.hpp"

namespace prosthetic::game {

// How the game looks (a workshop: kraft paper, cardboard, tape and stickers), loaded from
// assets/theme.json and reloaded when the file is saved. Purely visual: the simulation never
// reads it.
struct Theme {
    Color background{0.91f, 0.824f, 0.651f, 1.0f};     // Kraft paper behind every screen.
    Color backgroundDot{0.812f, 0.698f, 0.498f, 1.0f}; // The dot grid printed on the kraft paper.
    Color terrain{0.753f, 0.569f, 0.373f, 1.0f};       // Cardboard: platforms and walls.
    Color terrainDark{0.659f, 0.478f, 0.298f, 1.0f};   // Cardboard edges and corrugation.
    Color hazard{0.878f, 0.282f, 0.243f, 1.0f};        // Red marker: hazards, warnings, mutators.
    Color debris{0.541f, 0.561f, 0.612f, 1.0f};        // Broken-off parts.
    Color text{0.165f, 0.165f, 0.165f, 1.0f};          // Ink.
    Color textSoft{0.353f, 0.239f, 0.11f, 1.0f};       // Pencil: secondary text.
    Color cursor{1.0f, 0.839f, 0.251f, 1.0f};          // Highlighter: selection and emphasis.
    Color paper{1.0f, 0.98f, 0.941f, 1.0f};            // Cards, index cards and notebook pages.
    Color paperLine{0.737f, 0.827f, 0.918f, 1.0f};     // Ruled lines on notebook paper.
    Color tape{0.957f, 0.91f, 0.69f, 1.0f};            // Masking tape.
    Color sticky{1.0f, 0.902f, 0.42f, 1.0f};           // Sticky notes.
    Color mat{0.247f, 0.49f, 0.353f, 1.0f};            // The cutting mat under the bench's blueprint.
    Color matLine{0.561f, 0.765f, 0.635f, 1.0f};       // The cutting mat's grid.
    Color shadow{0.353f, 0.239f, 0.11f, 1.0f};         // Drop shadows (drawn translucent).
    Color button{1.0f, 0.549f, 0.259f, 1.0f};          // Buttons that move the game on.
    Color outline{1.0f, 1.0f, 1.0f, 1.0f};             // The white edge around stickers.
    // Player colours follow the prototype: orange, blue, green, pink.
    std::array<Color, input::kMaxLocalPlayers> players{{{1.0f, 0.55f, 0.26f, 1.0f},
                                                        {0.24f, 0.72f, 1.0f, 1.0f},
                                                        {0.36f, 0.86f, 0.45f, 1.0f},
                                                        {1.0f, 0.45f, 0.75f, 1.0f}}};
};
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
