#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <memory>

#include "Match/MatchFlow.hpp"
#include "Theme.hpp"
#include "View/ClickZones.hpp"
#include "View/RigPreview.hpp"

namespace nuts_bolts::game {

// The contest card before each build: the coming contest, how it is won, what to watch out for
// and which parts help; beside it the ways to start (templates for the contest, or last round's
// rig) as cards to click, each showing its rig. 開始組裝！ (or Enter) starts the build from
// the chosen card.
struct BriefView {
    std::array<std::unique_ptr<RigPreview>, BRIEF_OPTIONS> previews;

    void Render(SDL_Renderer* r, MatchFlow& match, SDL_FRect screen, const Theme& theme, ClickZones& zones);
};

} // namespace nuts_bolts::game
