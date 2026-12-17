#include "View/ReplayScreen.hpp"

#include <cstdio>

#include "Arena/ReplayArena.hpp"
#include "Contest/ContestRules.hpp"
#include "View/Draw2d.hpp"
#include "View/MatchView.hpp"

namespace nuts_bolts::game {

namespace {
constexpr f32 HOLD_SECONDS = 2.0f;
}

ReplayScreen::ReplayScreen(SDL_Renderer* r, f32 width, f32 height, InputLog recorded)
    : renderer(r), screen{0.0f, 0.0f, width, height}, log(std::move(recorded)) {
    Restart();
}

void ReplayScreen::Restart() {
    arena = CreateReplayArena(log);
    if (view == nullptr) {
        view = std::make_unique<ArenaView>(renderer, *arena, screen, 24.0f);
    } else {
        view->SetArena(*arena);
    }
    nextTick = 0;
    endHoldSeconds = HOLD_SECONDS;
    FrameContest(*view, arena->world, true);
}

void ReplayScreen::Step(f32 dt) {
    if (nextTick < log.ticks.size()) {
        const u64 h = ReplayTick(*arena, log, nextTick);
        if (h != log.ticks[nextTick].hash && firstMismatchTick == NO_MISMATCH) {
            firstMismatchTick = nextTick;
        }
        ++nextTick;
        return;
    }
    endHoldSeconds -= dt;
    if (endHoldSeconds <= 0.0f) {
        Restart();
    }
}

void ReplayScreen::Render(const Theme& theme, f32 alpha) {
    SDL_Renderer* r = renderer;
    FrameContest(*view, arena->world, false);
    view->Render(alpha, theme);
    DrawContestDecor(r, *view, arena->world, theme);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, 0.0f, 0.0f, 0.0f, 0.55f);
    const SDL_FRect bar{screen.x, screen.y, screen.w, 44.0f};
    SDL_RenderFillRect(r, &bar);
    char line[96];
    std::snprintf(line, sizeof line, "REPLAY  %s  SEED %llu", GetContestRules(log.setup.contest).name,
                  static_cast<unsigned long long>(log.setup.seed));
    DrawUiText(r, Vec2{screen.x + 14.0f, screen.y + 12.0f}, 16.0f, theme.cursor, line);
    std::snprintf(line, sizeof line, "TICK %u/%u", nextTick, static_cast<unsigned>(log.ticks.size()));
    DrawUiText(r, Vec2{screen.x + screen.w - MeasureTextWidth(line, 16.0f) - 14.0f, screen.y + 12.0f}, 16.0f,
               theme.text, line);
    if (firstMismatchTick == NO_MISMATCH) {
        DrawUiText(r, Vec2{screen.x + 14.0f, screen.y + screen.h - 28.0f}, 16.0f, theme.text,
                   "HASH MATCHES THE RECORDING EVERY TICK");
    } else {
        std::snprintf(line, sizeof line, "DESYNC AT TICK %u", firstMismatchTick);
        DrawUiText(r, Vec2{screen.x + 14.0f, screen.y + screen.h - 28.0f}, 16.0f, theme.hazard, line);
    }
}

} // namespace nuts_bolts::game
