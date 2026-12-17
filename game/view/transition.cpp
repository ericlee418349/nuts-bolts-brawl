#include "view/transition.hpp"

#include <algorithm>

#include "view/craft.hpp"
#include "view/draw2d.hpp"

namespace nuts_bolts::game {

f32 GetTransitionSlide(f32 age) {
    const f32 t = std::clamp((age - TRANSITION_HOLD) / TRANSITION_SLIDE, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t); // eases in and out
}

void Transition::Start(std::string_view text) {
    title = text;
    ageSeconds = 0.0f;
}

void Transition::Draw(SDL_Renderer* r, SDL_FRect screen, const Theme& theme, f32 frameSeconds) {
    if (!IsActive()) {
        return;
    }
    const f32 dx = -GetTransitionSlide(ageSeconds) * (screen.w + 80.0f);
    const SDL_FRect sheet{screen.x + dx, screen.y, screen.w, screen.h};
    DrawKraft(r, sheet, theme);
    // A torn-looking right edge: a strip of shadow so the sheet reads as paper over the screen.
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    const Color shade = WithAlpha(theme.shadow, 0.3f);
    SDL_SetRenderDrawColorFloat(r, shade.r, shade.g, shade.b, shade.a);
    const SDL_FRect edge{sheet.x + sheet.w, sheet.y, 8.0f, sheet.h};
    SDL_RenderFillRect(r, &edge);
    const Vec2 c{sheet.x + sheet.w * 0.5f, sheet.y + sheet.h * 0.5f};
    const f32 w = std::max(360.0f, MeasureTextWidth(title, 56.0f) + 120.0f);
    const f32 angle = GetTilt(static_cast<u32>(title.size()), 2.5f);
    DrawCard(r, c, Vec2{w, 150.0f}, angle, theme.paper, theme, 6.0f);
    DrawTape(r, GetCardPoint(c, angle, Vec2{-w * 0.5f + 20.0f, -70.0f}), Vec2{110.0f, 30.0f}, angle - 0.6f,
             theme);
    DrawTape(r, GetCardPoint(c, angle, Vec2{w * 0.5f - 20.0f, -70.0f}), Vec2{110.0f, 30.0f}, angle + 0.6f,
             theme);
    DrawUiText(r, GetCardPoint(c, angle, Vec2{0.0f, -36.0f}), 56.0f, theme.text, title, TextAlign::Center,
               angle);
    ageSeconds += frameSeconds;
}

} // namespace nuts_bolts::game
