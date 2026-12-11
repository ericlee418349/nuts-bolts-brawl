#include "draw.hpp"

#include "platform/render_systems.hpp"

namespace prosthetic::game {

using platform::drawCircle;
using platform::fillCircle;

namespace {

const char* buttonLabel(u8 mask) {
    switch (mask) {
    case kButtonJump:
        return "JUMP";
    case kButtonPick:
        return "PICK";
    case kButtonAction1:
        return "1";
    case kButtonAction2:
        return "2";
    case kButtonAction3:
        return "3";
    case kButtonAction4:
        return "4";
    default:
        return "";
    }
}

} // namespace

void drawTouchOverlay(SDL_Renderer* r, ecs::World& inputWorld) {
    const SDL_FColor outline{1.0f, 1.0f, 1.0f, 0.55f};
    const SDL_FColor pressedFill{1.0f, 0.62f, 0.26f, 0.75f};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    inputWorld.query<input::TouchStick>().each([&](ecs::Entity, input::TouchStick& s) {
        if (s.active) {
            drawCircle(r, s.base, s.radius, outline);
            fillCircle(r, s.knob, s.radius * 0.45f, pressedFill);
        } else {
            drawCircle(r, s.rest, s.radius, SDL_FColor{1.0f, 1.0f, 1.0f, 0.2f}); // idle hint
        }
    });

    inputWorld.query<input::TouchButton>().each([&](ecs::Entity, input::TouchButton& b) {
        if (b.held) {
            fillCircle(r, b.center, b.radius, pressedFill);
        }
        drawCircle(r, b.center, b.radius, outline);
        const char* label = buttonLabel(b.mask);
        // SDL's debug font is 8x8 pixels per character.
        const f32 textW = 8.0f * static_cast<f32>(SDL_strlen(label));
        SDL_SetRenderDrawColor(r, 0xff, 0xff, 0xff, 0xff);
        SDL_RenderDebugText(r, b.center.x - textW * 0.5f, b.center.y - 4.0f, label);
    });
}

} // namespace prosthetic::game
