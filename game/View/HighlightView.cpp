#include "View/HighlightView.hpp"

#include <algorithm>
#include <cmath>
#include <string>

#include "Arena/ReplayArena.hpp"
#include "Contest/ContestRules.hpp"
#include "Ecs/Singleton.hpp"
#include "Replay/InputLog.hpp"
#include "Rig/RigComponents.hpp"
#include "View/Craft.hpp"
#include "View/Draw2d.hpp"
#include "View/Labels.hpp"
#include "View/MatchView.hpp"

namespace nuts_bolts::game {

namespace {

constexpr u32 CATCH_UP_PER_FRAME = 300; // about 7.5 ms of simulation
constexpr f32 BAR = 64.0f;              // film strip bars top and bottom
constexpr f32 TICK_SECONDS = 1.0f / 60.0f;

void FillBox(SDL_Renderer* r, SDL_FRect box, Color c) {
    SDL_SetRenderDrawColorFloat(r, c.r, c.g, c.b, c.a);
    SDL_RenderFillRect(r, &box);
}

const char* GetSeatName(MatchFlow& m, u8 seat) {
    return seat < MAX_CONTESTANTS ? GetSeatLabel(m.GetPlayer(seat).isHuman != 0, seat, m.PeopleCount()) : "";
}

// Where the camera looks: the fixed field for the ring and sumo, else close on the player the
// moment is about.
void FrameHighlight(ArenaView& view, ecs::World& arena, u8 focus, u8 other, bool shouldSnap) {
    const ContestType contest = GetContestClock(arena).contest;
    if (contest == ContestType::Ring || contest == ContestType::Sumo) {
        FrameContest(view, arena, shouldSnap);
        return;
    }
    const auto rigAt = [&](u8 seat) -> std::optional<Vec2> {
        const Contestant* c = seat < MAX_CONTESTANTS ? FindContestant(arena, seat) : nullptr;
        return c != nullptr && arena.IsAlive(c->rig) ? view.GetSmoothPosition(c->rig) : std::nullopt;
    };
    std::optional<Vec2> at = rigAt(focus);
    if (!at) {
        at = rigAt(other); // the one it happened to is gone: stay with the one who did it
    }
    if (!at.has_value()) {
        FrameContest(view, arena, shouldSnap);
        return;
    }
    view.FrameArea(*at - Vec2{11.0f, 5.0f}, *at + Vec2{11.0f, 8.0f}, 14.0f, 40.0f, shouldSnap);
}

} // namespace

void HighlightView::Render(SDL_Renderer* r, MatchFlow& m, SDL_FRect screen, const Theme& theme,
                           f32 frameSeconds) {
    Arena* live = m.Stage().arena.get();
    const HighlightReel& reel = ecs::GetSingleton<HighlightReel>(m.world);
    if (live == nullptr || reel.end <= reel.start) {
        DrawKraft(r, screen, theme);
        return;
    }
    const InputLog& log = ecs::GetSingleton<InputLog>(live->world);
    if (shownSerial != reel.serial || arena == nullptr) {
        shownSerial = reel.serial;
        arena = CreateReplayArena(log);
        if (view == nullptr) {
            view = std::make_unique<ArenaView>(r, *arena, screen, 24.0f);
        } else {
            view->SetArena(*arena);
        }
        nextTick = 0;
        ticksOwed = 0.0f;
        playedSeconds = 0.0f;
        isFramed = false;
    }
    const u32 end = std::min(reel.end, static_cast<u32>(log.ticks.size()));
    // Catch up to the window without drawing.
    for (u32 n = 0; nextTick < reel.start && n < CATCH_UP_PER_FRAME; ++n) {
        ReplayTick(*arena, log, nextTick++);
    }
    if (nextTick < reel.start) {
        DrawKraft(r, screen, theme);
        DrawOutlinedText(r, Vec2{screen.x + 0.5f * screen.w, screen.y + 0.5f * screen.h - 20.0f}, 40.0f,
                         theme.paper, theme.text, "倒帶中……", TextAlign::Center);
        return;
    }
    // The window, at half speed.
    playedSeconds += frameSeconds;
    ticksOwed += frameSeconds * HIGHLIGHT_SPEED / TICK_SECONDS;
    while (ticksOwed >= 1.0f && nextTick < end) {
        ReplayTick(*arena, log, nextTick++);
        ticksOwed -= 1.0f;
        for (const GameEvent& e : ecs::GetSingleton<GameEvents>(arena->world).events) {
            ++sounds.serial;
            sounds.items[sounds.serial % sounds.items.size()] = SoundEvent{e, sounds.serial};
        }
    }
    const f32 alpha = nextTick < end ? std::clamp(ticksOwed, 0.0f, 1.0f) : 1.0f;
    view->Sync(alpha, frameSeconds);
    FrameHighlight(*view, arena->world, reel.bestMoment.player, reel.bestMoment.other, !isFramed);
    isFramed = true;
    view->Render(alpha, theme);
    DrawContestDecor(r, *view, arena->world, theme);

    // A dashed ring in the player's colour round the one the moment is about; once that rig is
    // gone (knocked off, out), round the one who did it.
    const Color focusColor = theme.players[reel.bestMoment.player % theme.players.size()]; // the caption
    const auto rigOf = [&](u8 seat) -> std::optional<Vec2> {
        const Contestant* c = seat < MAX_CONTESTANTS ? FindContestant(arena->world, seat) : nullptr;
        return c != nullptr && arena->world.IsAlive(c->rig) ? view->GetSmoothPosition(c->rig) : std::nullopt;
    };
    std::optional<u8> ringed;
    if (rigOf(reel.bestMoment.player)) {
        ringed = reel.bestMoment.player;
    } else if (rigOf(reel.bestMoment.other)) {
        ringed = reel.bestMoment.other;
    }
    if (ringed) {
        const f32 pulse = 1.0f + 0.08f * std::sin(playedSeconds * 6.0f);
        DrawRing(r, view->ToScreen(*rigOf(*ringed)), 2.2f * view->Camera().pixelsPerUnit * pulse, 4.0f,
                 theme.players[*ringed % theme.players.size()], true);
    }
    // Which rig is whose, as in the live contest: 你, or 1P-4P.
    for (u8 p = 0; p < m.PlayerCount(); ++p) {
        if (m.GetPlayer(p).isHuman == 0) {
            continue;
        }
        if (const std::optional<Vec2> rig = rigOf(p)) {
            const Vec2 at = view->ToScreen(*rig + Vec2{0.0f, 2.6f});
            DrawOutlinedText(r, at - Vec2{0.0f, 14.0f}, 26.0f, theme.players[p % theme.players.size()],
                             theme.text, GetSeatName(m, p), TextAlign::Center);
        }
    }

    // Film strip: dark bars, a blinking dot, the caption and how far along it is.
    const Color bar{0.09f, 0.08f, 0.07f, 1.0f}; // opaque: nothing of the world shows through
    FillBox(r, SDL_FRect{screen.x, screen.y, screen.w, BAR}, bar);
    FillBox(r, SDL_FRect{screen.x, screen.y + screen.h - BAR, screen.w, BAR}, bar);
    if (std::fmod(playedSeconds, 1.0f) < 0.6f) {
        FillDisc(r, Vec2{screen.x + 34.0f, screen.y + 0.5f * BAR}, 9.0f, theme.hazard);
    }
    DrawUiText(r, Vec2{screen.x + 54.0f, screen.y + 0.5f * BAR - 14.0f}, 28.0f, theme.paper, "精彩重播");
    DrawUiText(r, Vec2{screen.x + screen.w - 24.0f, screen.y + 0.5f * BAR - 11.0f}, 22.0f, theme.cursor,
               "慢動作 ×0.5", TextAlign::Right);
    const f32 done =
        static_cast<f32>(nextTick - reel.start) / static_cast<f32>(std::max(1u, end - reel.start));
    FillBox(r, SDL_FRect{screen.x, screen.y + BAR - 4.0f, screen.w * done, 4.0f}, theme.hazard);

    const std::string caption =
        FormatHighlightCaption(reel.bestMoment.type, GetSeatName(m, reel.bestMoment.player),
                               GetSeatName(m, reel.bestMoment.other), reel.bestMoment.isTrapFall != 0);
    DrawUiText(r, Vec2{screen.x + 0.5f * screen.w, screen.y + screen.h - 0.5f * BAR - 16.0f}, 32.0f,
               WithAlpha(focusColor, 1.0f), caption, TextAlign::Center);
    DrawUiText(r, Vec2{screen.x + screen.w - 24.0f, screen.y + screen.h - 0.5f * BAR - 10.0f}, 18.0f,
               ScaleColor(theme.paper, 0.8f), "Enter 跳過", TextAlign::Right);
}

} // namespace nuts_bolts::game
