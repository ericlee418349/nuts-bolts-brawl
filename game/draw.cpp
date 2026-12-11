#include "draw.hpp"

#include <array>
#include <cmath>
#include <cstddef>

namespace po::game {

namespace {

constexpr int kCircleSegments = 40;
constexpr f32 kTwoPi = 6.28318530718f;

// Points on the circle, the first repeated at the end so a line strip closes.
std::array<SDL_FPoint, kCircleSegments + 1> circlePoints(Vec2 c, f32 radius) {
    std::array<SDL_FPoint, kCircleSegments + 1> pts{};
    for (int i = 0; i <= kCircleSegments; ++i) {
        const f32 a = kTwoPi * static_cast<f32>(i) / static_cast<f32>(kCircleSegments);
        pts[static_cast<std::size_t>(i)] = SDL_FPoint{c.x + radius * std::cos(a), c.y + radius * std::sin(a)};
    }
    return pts;
}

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

void drawCircle(SDL_Renderer* r, Vec2 center, f32 radius, SDL_FColor color) {
    const auto pts = circlePoints(center, radius);
    SDL_SetRenderDrawColorFloat(r, color.r, color.g, color.b, color.a);
    SDL_RenderLines(r, pts.data(), static_cast<int>(pts.size()));
}

void fillCircle(SDL_Renderer* r, Vec2 center, f32 radius, SDL_FColor color) {
    // Triangle fan as an indexed list: vertex 0 is the center.
    const auto pts = circlePoints(center, radius);
    std::array<SDL_Vertex, kCircleSegments + 2> verts{};
    verts[0] = SDL_Vertex{SDL_FPoint{center.x, center.y}, color, SDL_FPoint{0.0f, 0.0f}};
    for (std::size_t i = 0; i < pts.size(); ++i) {
        verts[i + 1] = SDL_Vertex{pts[i], color, SDL_FPoint{0.0f, 0.0f}};
    }
    std::array<int, kCircleSegments * 3> indices{};
    for (int i = 0; i < kCircleSegments; ++i) {
        const auto k = static_cast<std::size_t>(i) * 3;
        indices[k] = 0;
        indices[k + 1] = i + 1;
        indices[k + 2] = i + 2;
    }
    SDL_RenderGeometry(r, nullptr, verts.data(), static_cast<int>(verts.size()), indices.data(),
                       static_cast<int>(indices.size()));
}

void drawTouchOverlay(SDL_Renderer* r, const input::TouchControls& touch) {
    const input::TouchLayout& l = touch.layout();
    const SDL_FColor outline{1.0f, 1.0f, 1.0f, 0.55f};
    const SDL_FColor pressedFill{1.0f, 0.62f, 0.26f, 0.75f};
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);

    if (touch.stickActive()) {
        drawCircle(r, touch.stickBase(), l.stickRadius, outline);
        fillCircle(r, touch.stickKnob(), l.stickRadius * 0.45f, pressedFill);
    } else {
        // Hint where the stick zone is: a faint ghost stick in its middle.
        const Vec2 ghost{l.stickZoneRight * 0.4f, l.height * 0.72f};
        drawCircle(r, ghost, l.stickRadius, SDL_FColor{1.0f, 1.0f, 1.0f, 0.2f});
    }

    for (u32 i = 0; i < input::kTouchButtonCount; ++i) {
        const input::TouchButton& b = l.buttons[i];
        if (touch.buttonHeld(i)) {
            fillCircle(r, b.center, b.radius, pressedFill);
        }
        drawCircle(r, b.center, b.radius, outline);
        const char* label = buttonLabel(b.mask);
        // SDL's debug font is 8x8 pixels per character.
        const f32 textW = 8.0f * static_cast<f32>(SDL_strlen(label));
        SDL_SetRenderDrawColor(r, 0xff, 0xff, 0xff, 0xff);
        SDL_RenderDebugText(r, b.center.x - textW * 0.5f, b.center.y - 4.0f, label);
    }
}

} // namespace po::game
