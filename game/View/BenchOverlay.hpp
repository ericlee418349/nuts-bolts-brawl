#pragma once

#include <SDL3/SDL.h>

#include <memory>
#include <string>

#include "Bench/BuildBench.hpp"
#include "Theme.hpp"
#include "View/ArenaView.hpp"
#include "View/ClickZones.hpp"
#include "View/RigPreview.hpp"

namespace nuts_bolts::game {

// A part drawn from its shapes as a sticker in fill, fitted into box (the tray, the market).
void DrawPartIcon(SDL_Renderer* r, PartType type, SDL_FRect box, Color fill, const Theme& theme);

// What the bench screen says around the work.
struct BenchHeader {
    std::string title;     // the round and contest, e.g. "第 1 輪　窄橋競速"; empty on the bench alone
    bool hasMatch = false; // there is a match to be ready for: shows 準備好了！
    f32 secondsLeft = 0.0f; // the build's time left; 0 when it waits for ready
};

// One player's build bench, laid out on a desk:
//   a tape strip along the top with the three steps (the current one highlighted) and the title;
//   the cutting mat (left) with the design standing still: click a socket circle to choose it,
//     right click to remove what sits there; key stickers show which key drives which part;
//     an index card for the chosen socket: the part, what it does, its keys and 拆掉;
//   the test track (right): the test rig driven by the keyboard, the keys for this design
//     and 重來;
//   the part tray (bottom): one card per part with its real shape and price;
//   a sticky note with the budget and the ready button (bottom right).
// The test track's view and the mat's preview are kept between frames and re-target
// themselves when a new bench opens.
struct BenchPane {
    std::unique_ptr<ArenaView> drive;
    std::unique_ptr<RigPreview> preview;
    u64 boundSerial = 0; // Arena::serial the test track shows

    void Render(SDL_Renderer* r, BuildBench& bench, u32 player, SDL_FRect screen, f32 alpha,
                const Theme& theme, ClickZones& zones, const BenchHeader& header);
};

} // namespace nuts_bolts::game
