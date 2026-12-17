#include "view/banter_layer.hpp"

#include <algorithm>
#include <array>
#include <optional>

#include "event/events.hpp"
#include "event/ghosts.hpp"
#include "fx/banter.hpp"
#include "view/craft.hpp"
#include "view/draw2d.hpp"
#include "view/labels.hpp"

namespace nuts_bolts::game {

namespace {

constexpr f32 kTextPx = 20.0f;
constexpr f32 kNamePx = 14.0f;
constexpr f32 kBubblePadding = 10.0f;
constexpr f32 kBubbleLift = 46.0f; // bubble bottom this far above the rig's centre
constexpr f32 kPopSeconds = 0.12f;
constexpr f32 kTopBar = 56.0f;     // the contest's title strip
constexpr f32 kBottomBar = 120.0f; // the player cards and the key line

bool isArenaOnScreen(const MatchView& view, MatchFlow& match) {
    const MatchPhase p = view.shownPhase;
    return view.contestView != nullptr && match.stage().arena != nullptr &&
           (p == MatchPhase::Countdown || p == MatchPhase::Play || p == MatchPhase::Outro);
}

// Where the speaker is drawn this frame, in screen pixels.
std::optional<Vec2> findSpeakerSpot(MatchView& view, MatchFlow& match, u8 seat) {
    if (!isArenaOnScreen(view, match)) {
        return std::nullopt;
    }
    ecs::World& arena = match.stage().arena->world;
    if (const Contestant* c = findContestant(arena, seat); c != nullptr && arena.isAlive(c->rig)) {
        if (const std::optional<Vec2> at = view.contestView->getSmoothPosition(c->rig)) {
            return view.contestView->toScreen(*at);
        }
    }
    if (const Ghost* g = findGhost(arena, seat)) {
        return view.contestView->toScreen(g->position);
    }
    return std::nullopt;
}

} // namespace

void drawBanter(SDL_Renderer* r, ecs::World& fx, MatchFlow& match, MatchView& view, const Theme& theme) {
    u32 stacked = 0;
    fx.query<BanterLine>().each([&](ecs::Entity, const BanterLine& c) {
        const char* text = getQuipLine(getSeatPersona(c.seat), c.quip, c.variantIndex);
        const char* name = getSeatLabel(false, c.seat);
        const f32 w = std::max(measureTextWidth(text, kTextPx), measureTextWidth(name, kNamePx)) +
                      2.0f * kBubblePadding;
        const f32 h = kNamePx + kTextPx + 2.0f * kBubblePadding + 4.0f;
        // Pops up from a little lower in its first moment.
        const f32 rise = std::min(1.0f, c.ageSeconds / kPopSeconds);
        const std::optional<Vec2> spot = findSpeakerSpot(view, match, c.seat);
        Vec2 tail;
        Vec2 center;
        if (spot.has_value()) {
            tail = *spot - Vec2{0.0f, 0.6f * kBubbleLift};
            center = *spot - Vec2{0.0f, kBubbleLift + 0.5f * h + 10.0f * (1.0f - rise)};
        } else {
            // Nobody to point at (results, market...): a column at the right edge, away from the
            // centre banner, with no tail, so it never seems to point at someone else's card.
            center = Vec2{view.screen.w - 40.0f - 0.5f * w, view.screen.h - kBottomBar - 0.5f * h -
                                                                static_cast<f32>(stacked) * (h + 12.0f) +
                                                                10.0f * (1.0f - rise)};
            ++stacked;
        }
        // Keep the whole bubble on screen.
        center.x = std::clamp(center.x, view.screen.x + 0.5f * w + 6.0f,
                              view.screen.x + view.screen.w - 0.5f * w - 6.0f);
        center.y = std::clamp(center.y, view.screen.y + kTopBar + 0.5f * h,
                              view.screen.y + view.screen.h - kBottomBar - 0.5f * h);
        const f32 angle = getTilt(static_cast<u32>(c.seat) * 31u + c.variantIndex, 2.0f);
        const Color color = theme.players[c.seat % theme.players.size()];
        // The tail first, so the card covers its root.
        if (spot.has_value()) {
            const f32 baseX = std::clamp(tail.x, center.x - 0.5f * w + 14.0f, center.x + 0.5f * w - 14.0f);
            const std::array<Vec2, 3> tri{Vec2{baseX - 9.0f, center.y + 0.5f * h - 2.0f},
                                          Vec2{baseX + 9.0f, center.y + 0.5f * h - 2.0f}, tail};
            fillConvex(r, tri, theme.paper);
        }
        drawCard(r, center, Vec2{w, h}, angle, theme.paper, theme);
        fillQuad(r, makeTurnedRect(center - Vec2{0.5f * w - 3.0f, 0.0f}, Vec2{6.0f, h}, angle), color);
        const Vec2 top = center - Vec2{0.5f * w - kBubblePadding, 0.5f * h - kBubblePadding + 2.0f};
        drawText(r, top, kNamePx, scaleColor(color, 0.75f), name);
        drawText(r, top + Vec2{0.0f, kNamePx + 4.0f}, kTextPx, theme.text, text);
    });
}

} // namespace nuts_bolts::game
