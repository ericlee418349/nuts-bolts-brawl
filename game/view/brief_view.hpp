#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <memory>

#include "match/match.hpp"
#include "theme.hpp"
#include "view/click_zones.hpp"
#include "view/rig_preview.hpp"

namespace nuts_bolts::game {

// The contest card before each build: the coming contest, how it is won, what to watch out for
// and which parts help; beside it the ways to start (templates for the contest, or last round's
// rig) as cards to click, each showing its rig. 開始組裝！ (or Enter) starts the build from
// the chosen card.
struct BriefView {
    std::array<std::unique_ptr<RigPreview>, kBriefOptions> previews;

    void render(SDL_Renderer* r, MatchFlow& match, SDL_FRect screen, const Theme& theme, ClickZones& zones);
};

} // namespace nuts_bolts::game
