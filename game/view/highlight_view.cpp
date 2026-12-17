#include "view/highlight_view.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "arena/replay_arena.hpp"
#include "ecs/singleton.hpp"
#include "event/events.hpp"
#include "replay/input_log.hpp"
#include "rig/rig_components.hpp"
#include "view/craft.hpp"
#include "view/draw2d.hpp"
#include "view/labels.hpp"
#include "view/match_view.hpp"

namespace nuts_bolts::game {

namespace {

constexpr u32 kCatchUpPerFrame = 300; // about 7.5 ms of simulation
constexpr f32 kBar = 64.0f;           // film strip bars top and bottom
constexpr f32 kTickSeconds = 1.0f / 60.0f;

void fillBox(SDL_Renderer* r, SDL_FRect box, Color c) {
    SDL_SetRenderDrawColorFloat(r, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(r, &box);
}

const char* nameOf(MatchFlow& m, u8 seat) {
    return seat < kMaxContestants ? seatLabel(m.player(seat).human != 0, seat, m.people()) : "";
}

// Where the camera looks: the fixed field for the ring and sumo, else close on the player the
// moment is about.
void frameHighlight(ArenaView& view, ecs::World& arena, u8 focus, u8 other, bool snap) {
    const EventId id = eventClock(arena).id;
    if (id == EventId::Ring || id == EventId::Sumo) {
        frameEvent(view, arena, snap);
        return;
    }
    const auto rigAt = [&](u8 seat) -> std::optional<Vec2> {
        const Contestant* c = seat < kMaxContestants ? findContestant(arena, seat) : nullptr;
        return c != nullptr && arena.alive(c->rig) ? view.smoothPosition(c->rig) : std::nullopt;
    };
    std::optional<Vec2> at = rigAt(focus);
    if (!at) {
        at = rigAt(other); // the one it happened to is gone: stay with the one who did it
    }
    if (!at.has_value()) {
        frameEvent(view, arena, snap);
        return;
    }
    view.frame(*at - Vec2{11.0f, 5.0f}, *at + Vec2{11.0f, 8.0f}, 14.0f, 40.0f, snap);
}

} // namespace

void HighlightView::render(SDL_Renderer* r, MatchFlow& m, SDL_FRect screen, const Theme& theme,
                           f32 frameSeconds) {
    Arena* live = m.stage().arena.get();
    const HighlightReel& reel = ecs::singleton<HighlightReel>(m.world);
    if (live == nullptr || reel.end <= reel.start) {
        drawKraft(r, screen, theme);
        return;
    }
    const InputLog& log = ecs::singleton<InputLog>(live->world);
    if (shownSerial != reel.serial || arena == nullptr) {
        shownSerial = reel.serial;
        arena = replayArena(log);
        if (view == nullptr) {
            view = std::make_unique<ArenaView>(r, *arena, screen, 24.0f);
        } else {
            view->setArena(*arena);
        }
        next = 0;
        ticksOwed = 0.0f;
        time = 0.0f;
        framed = false;
    }
    const u32 end = std::min(reel.end, static_cast<u32>(log.ticks.size()));
    // Catch up to the window without drawing.
    for (u32 n = 0; next < reel.start && n < kCatchUpPerFrame; ++n) {
        replayTick(*arena, log, next++);
    }
    if (next < reel.start) {
        drawKraft(r, screen, theme);
        drawOutlinedText(r, Vec2{screen.x + 0.5f * screen.w, screen.y + 0.5f * screen.h - 20.0f}, 40.0f,
                         theme.paper, theme.text, "倒帶中……", TextAlign::Center);
        return;
    }
    // The window, at half speed.
    time += frameSeconds;
    ticksOwed += frameSeconds * kHighlightSpeed / kTickSeconds;
    while (ticksOwed >= 1.0f && next < end) {
        replayTick(*arena, log, next++);
        ticksOwed -= 1.0f;
        for (const GameEvent& e : ecs::singleton<GameEvents>(arena->world).events) {
            ++sounds.serial;
            sounds.items[sounds.serial % sounds.items.size()] = SoundEvent{e, sounds.serial};
        }
    }
    const f32 alpha = next < end ? std::clamp(ticksOwed, 0.0f, 1.0f) : 1.0f;
    view->sync(alpha, frameSeconds);
    frameHighlight(*view, arena->world, reel.best.player, reel.best.other, !framed);
    framed = true;
    view->render(alpha, theme);
    drawEventDecor(r, *view, arena->world, theme);

    // A dashed ring in the player's colour round the one the moment is about; once that rig is
    // gone (knocked off, out), round the one who did it.
    const Color focusColor = theme.players[reel.best.player % theme.players.size()]; // the caption
    const auto rigOf = [&](u8 seat) -> std::optional<Vec2> {
        const Contestant* c = seat < kMaxContestants ? findContestant(arena->world, seat) : nullptr;
        return c != nullptr && arena->world.alive(c->rig) ? view->smoothPosition(c->rig) : std::nullopt;
    };
    std::optional<u8> ringed;
    if (rigOf(reel.best.player)) {
        ringed = reel.best.player;
    } else if (rigOf(reel.best.other)) {
        ringed = reel.best.other;
    }
    if (ringed) {
        const f32 pulse = 1.0f + 0.08f * std::sin(time * 6.0f);
        drawRing(r, view->toScreen(*rigOf(*ringed)), 2.2f * view->camera().pixelsPerUnit * pulse, 4.0f,
                 theme.players[*ringed % theme.players.size()], true);
    }
    // Which rig is whose, as in the live event: 你, or 1P-4P.
    for (u8 p = 0; p < m.players(); ++p) {
        if (m.player(p).human == 0) {
            continue;
        }
        if (const std::optional<Vec2> rig = rigOf(p)) {
            const Vec2 at = view->toScreen(*rig + Vec2{0.0f, 2.6f});
            drawOutlinedText(r, at - Vec2{0.0f, 14.0f}, 26.0f, theme.players[p % theme.players.size()],
                             theme.text, nameOf(m, p), TextAlign::Center);
        }
    }

    // Film strip: dark bars, a blinking dot, the caption and how far along it is.
    const Color bar{0.09f, 0.08f, 0.07f, 1.0f}; // opaque: nothing of the world shows through
    fillBox(r, SDL_FRect{screen.x, screen.y, screen.w, kBar}, bar);
    fillBox(r, SDL_FRect{screen.x, screen.y + screen.h - kBar, screen.w, kBar}, bar);
    if (std::fmod(time, 1.0f) < 0.6f) {
        fillDisc(r, Vec2{screen.x + 34.0f, screen.y + 0.5f * kBar}, 9.0f, theme.hazard);
    }
    drawText(r, Vec2{screen.x + 54.0f, screen.y + 0.5f * kBar - 14.0f}, 28.0f, theme.paper, "精彩重播");
    drawText(r, Vec2{screen.x + screen.w - 24.0f, screen.y + 0.5f * kBar - 11.0f}, 22.0f, theme.cursor,
             "慢動作 ×0.5", TextAlign::Right);
    const f32 done = static_cast<f32>(next - reel.start) / static_cast<f32>(std::max(1u, end - reel.start));
    fillBox(r, SDL_FRect{screen.x, screen.y + kBar - 4.0f, screen.w * done, 4.0f}, theme.hazard);

    const std::string caption = highlightCaption(reel.best.type, nameOf(m, reel.best.player),
                                                 nameOf(m, reel.best.other), reel.best.trap != 0);
    drawText(r, Vec2{screen.x + 0.5f * screen.w, screen.y + screen.h - 0.5f * kBar - 16.0f}, 32.0f,
             withAlpha(focusColor, 1.0f), caption, TextAlign::Center);
    drawText(r, Vec2{screen.x + screen.w - 24.0f, screen.y + screen.h - 0.5f * kBar - 10.0f}, 18.0f,
             scaleColor(theme.paper, 0.8f), "Enter 跳過", TextAlign::Right);
}

} // namespace nuts_bolts::game
