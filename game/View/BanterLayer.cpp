#include "View/BanterLayer.hpp"

#include <algorithm>
#include <array>
#include <optional>

#include "Contest/ContestRules.hpp"
#include "Contest/Ghosts.hpp"
#include "Fx/Banter.hpp"
#include "View/Craft.hpp"
#include "View/Draw2d.hpp"
#include "View/Labels.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 TEXT_PX = 20.0f;
constexpr f32 NAME_PX = 14.0f;
constexpr f32 BUBBLE_PADDING = 10.0f;
constexpr f32 BUBBLE_LIFT = 46.0f; // bubble bottom this far above the rig's centre
constexpr f32 POP_SECONDS = 0.12f;
constexpr f32 TOP_BAR = 56.0f;     // the contest's title strip
constexpr f32 BOTTOM_BAR = 120.0f; // the player cards and the key line

bool IsArenaOnScreen(const MatchView& view, MatchFlow& match) {
    const MatchPhase p = view.shownPhase;
    return view.contestView != nullptr && match.Stage().arena != nullptr &&
           (p == MatchPhase::Countdown || p == MatchPhase::Play || p == MatchPhase::Outro);
}

// Where the speaker is drawn this frame, in screen pixels.
std::optional<Vec2> FindSpeakerSpot(MatchView& view, MatchFlow& match, u8 seat) {
    if (!IsArenaOnScreen(view, match)) {
        return std::nullopt;
    }
    ecs::World& arena = match.Stage().arena->world;
    if (const Contestant* c = FindContestant(arena, seat); c != nullptr && arena.IsAlive(c->rig)) {
        if (const std::optional<Vec2> at = view.contestView->GetSmoothPosition(c->rig)) {
            return view.contestView->ToScreen(*at);
        }
    }
    if (const Ghost* g = FindGhost(arena, seat)) {
        return view.contestView->ToScreen(g->position);
    }
    return std::nullopt;
}

} // namespace

void DrawBanter(SDL_Renderer* r, ecs::World& fx, MatchFlow& match, MatchView& view, const Theme& theme) {
    u32 stacked = 0;
    fx.Query<BanterLine>().Each([&](ecs::Entity, const BanterLine& c) {
        const char* text = GetQuipLine(GetSeatPersona(c.seat), c.quip, c.variantIndex);
        const char* name = GetSeatLabel(false, c.seat);
        const f32 w = std::max(MeasureTextWidth(text, TEXT_PX), MeasureTextWidth(name, NAME_PX)) +
                      2.0f * BUBBLE_PADDING;
        const f32 h = NAME_PX + TEXT_PX + 2.0f * BUBBLE_PADDING + 4.0f;
        // Pops up from a little lower in its first moment.
        const f32 rise = std::min(1.0f, c.ageSeconds / POP_SECONDS);
        const std::optional<Vec2> spot = FindSpeakerSpot(view, match, c.seat);
        Vec2 tail;
        Vec2 center;
        if (spot.has_value()) {
            tail = *spot - Vec2{0.0f, 0.6f * BUBBLE_LIFT};
            center = *spot - Vec2{0.0f, BUBBLE_LIFT + 0.5f * h + 10.0f * (1.0f - rise)};
        } else {
            // Nobody to point at (results, market...): a column at the right edge, away from the
            // centre banner, with no tail, so it never seems to point at someone else's card.
            center = Vec2{view.screen.w - 40.0f - 0.5f * w, view.screen.h - BOTTOM_BAR - 0.5f * h -
                                                                static_cast<f32>(stacked) * (h + 12.0f) +
                                                                10.0f * (1.0f - rise)};
            ++stacked;
        }
        // Keep the whole bubble on screen.
        center.x = std::clamp(center.x, view.screen.x + 0.5f * w + 6.0f,
                              view.screen.x + view.screen.w - 0.5f * w - 6.0f);
        center.y = std::clamp(center.y, view.screen.y + TOP_BAR + 0.5f * h,
                              view.screen.y + view.screen.h - BOTTOM_BAR - 0.5f * h);
        const f32 angle = GetTilt(static_cast<u32>(c.seat) * 31u + c.variantIndex, 2.0f);
        const Color color = theme.players[c.seat % theme.players.size()];
        // The tail first, so the card covers its root.
        if (spot.has_value()) {
            const f32 baseX = std::clamp(tail.x, center.x - 0.5f * w + 14.0f, center.x + 0.5f * w - 14.0f);
            const std::array<Vec2, 3> tri{Vec2{baseX - 9.0f, center.y + 0.5f * h - 2.0f},
                                          Vec2{baseX + 9.0f, center.y + 0.5f * h - 2.0f}, tail};
            FillConvex(r, tri, theme.paper);
        }
        DrawCard(r, center, Vec2{w, h}, angle, theme.paper, theme);
        FillQuad(r, MakeTurnedRect(center - Vec2{0.5f * w - 3.0f, 0.0f}, Vec2{6.0f, h}, angle), color);
        const Vec2 top = center - Vec2{0.5f * w - BUBBLE_PADDING, 0.5f * h - BUBBLE_PADDING + 2.0f};
        DrawUiText(r, top, NAME_PX, ScaleColor(color, 0.75f), name);
        DrawUiText(r, top + Vec2{0.0f, NAME_PX + 4.0f}, TEXT_PX, theme.text, text);
    });
}

} // namespace nuts_bolts::game
