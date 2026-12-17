#include "view/transition.hpp"

#include <algorithm>

#include "view/craft.hpp"
#include "view/draw2d.hpp"

namespace nuts_bolts::game {

f32 getTransitionSlide(f32 age) {
    const f32 t = std::clamp((age - kTransitionHold) / kTransitionSlide, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t); // eases in and out
}

void Transition::start(std::string_view text) {
    title = text;
    ageSeconds = 0.0f;
}

void Transition::draw(SDL_Renderer* r, SDL_FRect screen, const Theme& theme, f32 frameSeconds) {
    if (!isActive()) {
        return;
    }
    const f32 dx = -getTransitionSlide(ageSeconds) * (screen.w + 80.0f);
    const SDL_FRect sheet{screen.x + dx, screen.y, screen.w, screen.h};
    drawKraft(r, sheet, theme);
    // A torn-looking right edge: a strip of shadow so the sheet reads as paper over the screen.
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const Color shade = withAlpha(theme.shadow, 0.3f);
    SDL_SetRenderDrawColorFloat(r, shade.r, shade.g, shade.b, shade.a);
    const SDL_FRect edge{sheet.x + sheet.w, sheet.y, 8.0f, sheet.h};
    SDL_RenderFillRect(r, &edge);
    const Vec2 c{sheet.x + sheet.w * 0.5f, sheet.y + sheet.h * 0.5f};
    const f32 w = std::max(360.0f, measureTextWidth(title, 56.0f) + 120.0f);
    const f32 angle = getTilt(static_cast<u32>(title.size()), 2.5f);
    drawCard(r, c, Vec2{w, 150.0f}, angle, theme.paper, theme, 6.0f);
    drawTape(r, getCardPoint(c, angle, Vec2{-w * 0.5f + 20.0f, -70.0f}), Vec2{110.0f, 30.0f}, angle - 0.6f,
             theme);
    drawTape(r, getCardPoint(c, angle, Vec2{w * 0.5f - 20.0f, -70.0f}), Vec2{110.0f, 30.0f}, angle + 0.6f,
             theme);
    drawText(r, getCardPoint(c, angle, Vec2{0.0f, -36.0f}), 56.0f, theme.text, title, TextAlign::Center,
             angle);
    ageSeconds += frameSeconds;
}

} // namespace nuts_bolts::game
