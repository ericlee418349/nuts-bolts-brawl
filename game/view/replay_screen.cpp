#include "view/replay_screen.hpp"

#include <cstdio>

#include "arena/replay_arena.hpp"
#include "event/events.hpp"
#include "view/draw2d.hpp"
#include "view/match_view.hpp"

namespace nuts_bolts::game {

namespace {
constexpr f32 kHoldSeconds = 2.0f;
}

ReplayScreen::ReplayScreen(SDL_Renderer* r, f32 width, f32 height, InputLog recorded)
    : renderer(r), screen{0.0f, 0.0f, width, height}, log(std::move(recorded)) {
    restart();
}

void ReplayScreen::restart() {
    arena = createReplayArena(log);
    if (view == nullptr) {
        view = std::make_unique<ArenaView>(renderer, *arena, screen, 24.0f);
    } else {
        view->setArena(*arena);
    }
    nextTick = 0;
    endHoldSeconds = kHoldSeconds;
    frameContest(*view, arena->world, true);
}

void ReplayScreen::step(f32 dt) {
    if (nextTick < log.ticks.size()) {
        const u64 h = replayTick(*arena, log, nextTick);
        if (h != log.ticks[nextTick].hash && firstMismatchTick == kNoMismatch) {
            firstMismatchTick = nextTick;
        }
        ++nextTick;
        return;
    }
    endHoldSeconds -= dt;
    if (endHoldSeconds <= 0.0f) {
        restart();
    }
}

void ReplayScreen::render(const Theme& theme, f32 alpha) {
    SDL_Renderer* r = renderer;
    frameContest(*view, arena->world, false);
    view->render(alpha, theme);
    drawContestDecor(r, *view, arena->world, theme);
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_SetRenderDrawColorFloat(r, 0.0f, 0.0f, 0.0f, 0.55f);
    const SDL_FRect bar{screen.x, screen.y, screen.w, 44.0f};
    SDL_RenderFillRect(r, &bar);
    char line[96];
    std::snprintf(line, sizeof line, "REPLAY  %s  SEED %llu", getContestRules(log.setup.contest).name,
                  static_cast<unsigned long long>(log.setup.seed));
    drawText(r, Vec2{screen.x + 14.0f, screen.y + 12.0f}, 16.0f, theme.cursor, line);
    std::snprintf(line, sizeof line, "TICK %u/%u", nextTick, static_cast<unsigned>(log.ticks.size()));
    drawText(r, Vec2{screen.x + screen.w - measureTextWidth(line, 16.0f) - 14.0f, screen.y + 12.0f}, 16.0f,
             theme.text, line);
    if (firstMismatchTick == kNoMismatch) {
        drawText(r, Vec2{screen.x + 14.0f, screen.y + screen.h - 28.0f}, 16.0f, theme.text,
                 "HASH MATCHES THE RECORDING EVERY TICK");
    } else {
        std::snprintf(line, sizeof line, "DESYNC AT TICK %u", firstMismatchTick);
        drawText(r, Vec2{screen.x + 14.0f, screen.y + screen.h - 28.0f}, 16.0f, theme.hazard, line);
    }
}

} // namespace nuts_bolts::game
