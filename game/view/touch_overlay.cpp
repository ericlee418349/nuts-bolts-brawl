#include "view/touch_overlay.hpp"

#include "view/craft.hpp"
#include "view/draw2d.hpp"

namespace nuts_bolts::game {

namespace {

const char* GetButtonLabel(u8 mask) {
    switch (mask) {
    case ButtonJump:
        return "跳";
    case ButtonPick:
        return "撿";
    case ButtonAction1:
        return "1";
    case ButtonAction2:
        return "2";
    case ButtonAction3:
        return "3";
    case ButtonAction4:
        return "4";
    default:
        return "";
    }
}

constexpr Color OUTLINE{1.0f, 1.0f, 1.0f, 0.55f};
constexpr Color IDLE{1.0f, 1.0f, 1.0f, 0.2f};
constexpr Color PRESSED{1.0f, 0.62f, 0.26f, 0.75f};
constexpr f32 RING_WIDTH = 2.0f;

} // namespace

void DrawTouchOverlay(SDL_Renderer* r, ecs::World& inputWorld) {
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    inputWorld.Query<input::TouchStick>().Each([&](ecs::Entity, input::TouchStick& s) {
        if (s.isActive) {
            DrawRing(r, s.base, s.radius, RING_WIDTH, OUTLINE, false);
            FillDisc(r, s.knob, s.radius * 0.45f, PRESSED);
        } else {
            DrawRing(r, s.restPosition, s.radius, RING_WIDTH, IDLE, false); // idle hint
        }
    });

    inputWorld.Query<input::TouchButton>().Each([&](ecs::Entity, input::TouchButton& b) {
        if (b.isHeld) {
            FillDisc(r, b.center, b.radius, PRESSED);
        }
        DrawRing(r, b.center, b.radius, RING_WIDTH, OUTLINE, false);
        constexpr f32 LABEL_PX = 22.0f;
        DrawUiText(r, b.center - Vec2{0.0f, LABEL_PX * 0.6f}, LABEL_PX, Color{1.0f, 1.0f, 1.0f, 1.0f},
                   GetButtonLabel(b.mask), TextAlign::Center);
    });
}

} // namespace nuts_bolts::game
