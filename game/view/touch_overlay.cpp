#include "view/touch_overlay.hpp"

#include "view/craft.hpp"
#include "view/draw2d.hpp"

namespace nuts_bolts::game {

namespace {

const char* getButtonLabel(u8 mask) {
    switch (mask) {
    case kButtonJump:
        return "跳";
    case kButtonPick:
        return "撿";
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

constexpr Color kOutline{1.0f, 1.0f, 1.0f, 0.55f};
constexpr Color kIdle{1.0f, 1.0f, 1.0f, 0.2f};
constexpr Color kPressed{1.0f, 0.62f, 0.26f, 0.75f};
constexpr f32 kRingWidth = 2.0f;

} // namespace

void drawTouchOverlay(SDL_Renderer* r, ecs::World& inputWorld) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    inputWorld.query<input::TouchStick>().each([&](ecs::Entity, input::TouchStick& s) {
        if (s.isActive) {
            drawRing(r, s.base, s.radius, kRingWidth, kOutline, false);
            fillDisc(r, s.knob, s.radius * 0.45f, kPressed);
        } else {
            drawRing(r, s.restPosition, s.radius, kRingWidth, kIdle, false); // idle hint
        }
    });

    inputWorld.query<input::TouchButton>().each([&](ecs::Entity, input::TouchButton& b) {
        if (b.isHeld) {
            fillDisc(r, b.center, b.radius, kPressed);
        }
        drawRing(r, b.center, b.radius, kRingWidth, kOutline, false);
        constexpr f32 kLabelPx = 22.0f;
        drawText(r, b.center - Vec2{0.0f, kLabelPx * 0.6f}, kLabelPx, Color{1.0f, 1.0f, 1.0f, 1.0f},
                 getButtonLabel(b.mask), TextAlign::Center);
    });
}

} // namespace nuts_bolts::game
