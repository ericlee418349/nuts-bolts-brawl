#pragma once

#include <SDL3/SDL.h>

#include <optional>
#include <string_view>
#include <vector>

#include "Core/Color.hpp"
#include "Core/Math.hpp"
#include "Core/Types.hpp"
#include "Match/MatchFlow.hpp"
#include "Theme.hpp"

namespace nuts_bolts::game {

// The clickable parts of the screen drawn this frame. Views add a zone wherever they draw a
// control; a click then finds the request under the pointer. Rebuilt every frame, so what can
// be clicked is always what is on screen.
struct ClickZone {
    SDL_FRect rect;
    MatchRequest leftRequest;
    std::optional<MatchRequest> rightRequest; // a right click (none: a right click does nothing)
};

struct ClickZones {
    std::vector<ClickZone> items;
    Vec2 pointer{-1.0f, -1.0f}; // the mouse in screen pixels (off screen: none)

    ClickZones();
    void Clear() { items.clear(); }
    void Add(SDL_FRect rect, MatchRequest leftRequest,
             std::optional<MatchRequest> rightRequest = std::nullopt);
    bool IsHovered(SDL_FRect rect) const;
    // The request a click at p makes: the zone added last wins where zones overlap.
    std::optional<MatchRequest> FindRequestAt(Vec2 p, bool isRightButton) const;
};

bool IsInside(SDL_FRect rect, Vec2 p);

// A paper button: a card that lifts off its shadow under the pointer, filled with accent when
// on, with a centred label px pixels tall, and its click zone.
void DrawButton(SDL_Renderer* r, ClickZones& zones, SDL_FRect rect, std::string_view label, f32 px,
                const Theme& theme, Color accent, bool isOn, MatchRequest request);

} // namespace nuts_bolts::game
